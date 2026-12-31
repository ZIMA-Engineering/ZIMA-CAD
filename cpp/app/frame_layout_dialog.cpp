#include "assembly_workspace_window.hpp"
#include "frame_regeneration.hpp"
#include "resource_icon.hpp"
#include "component_file_dialog.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QToolButton>
#include <zima/workspace/frame_parts.hpp>
#include <zima/workspace/frame_neighbours.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QApplication>
#include <QKeyEvent>
#include <QPointer>
#include <QScopeGuard>
#include <QTreeWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace zima::app {
namespace {
namespace fr=workspace::frame;
using fr::Joint;
const QColor suppressed_member_color(125,125,125); // Same as suppressed occurrences in the Tree.
QString position_number(int i){return QString::number(i+1).rightJustified(2,'0');}
QString elbow_message(const std::exception& e){
    if(std::string_view(e.what())=="Unmatched fitting ports.")
        return QObject::tr("Choose a free component with two opposing ports.");
    if(std::string_view(e.what())=="No matching flange set.")
        return QObject::tr("Check the straight tube diameter, flange drilling, gasket and insertion depths.");
    const auto* clash=dynamic_cast<const fr::FittingClearanceError*>(&e);
    return clash&&clash->shortage_mm>0.?QObject::tr("Run %1 is %2 mm too short for the fittings. Move a node or change the fitting.")
                .arg(position_number(int(clash->position)),QLocale().toString(clash->shortage_mm,'g',8)):
            clash?QObject::tr("The fitting faces meet on run %1. There is no room for a pipe.").arg(position_number(int(clash->position))):
            QObject::tr("Check the elbow node. Both straight tubes must match a catalogue diameter and wall thickness.");
}
QString stock_name(const fr::Settings& s){return QString::fromStdString(s.section.stock);}
std::vector<fr::Point> preview_axis(const fr::Line& line){
    if(line.spline){
        std::vector<fr::Point> axis;
        for(const auto& p:line.spline->display)axis.push_back(p.point);
        return axis;
    }
    if(!line.arc.sweep)return {line.a,line.b};
    const int steps=std::max(2,int(std::ceil(std::abs(line.arc.sweep)*90./std::numbers::pi)));
    std::vector<fr::Point> result;
    result.reserve(steps+1);
    for(int j=0;j<=steps;++j)
        result.push_back(workspace::truss::on_path(line.a,line.b,line.arc,double(j)/steps));
    return result;
}
// Both previews use the same solved outlines. Only their viewing frames differ.
struct PlanProjection {
    fr::Point origin,x,y;
    bool tube_chain{};
    fr::Point silhouette(fr::Point tangent,fr::Point fallback)const{
        using namespace kernel;
        const auto axis=dimension_cross(dimension_cross(x,y),tangent);
        return dimension_dot(axis,axis)<1.e-20?fallback:dimension_unit(axis);
    }
    PlanProjection(const fr::Layout& g,fr::Point centre):origin(centre){
        using namespace kernel;
        if(g.spatial){
            tube_chain=!g.independent;
            x=dimension_unit({2.,-3.,0.});
            y=dimension_unit({3.,2.,6.});
            return;
        }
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
// Show the section through the tube axis in both planar previews. Keep
// the full blank envelope for stock lengths and the 3D rim for the View.
QPolygonF plan_outline(const fr::Member& m,const auto& project,const PlanProjection& frame){
    QPolygonF shape;
    if(frame.tube_chain&&!m.manual&&m.settings.section.tube()){
        // Project both visible generators of the cylinder or toroidal bend.
        // A section along local transverse would jump at a change of plane.
        using namespace kernel;
        const auto r=.5*m.settings.width(),R=m.bend_radius_mm;
        const auto depth=dimension_cross(m.tangent,m.transverse);
        const int steps=R?std::max(2,int(std::ceil(m.span_mm()/R*90./std::numbers::pi))):1;
        for(double side:{-r,r})for(int j=0;j<=steps;++j){
            const auto u=double(side<0.?j:steps-j)/steps;
            const auto theta=R?std::lerp(-m.reach_mm[0],m.reach_mm[1],u)/R:0.;
            const auto t=dimension_add(dimension_scale(m.tangent,std::cos(theta)),dimension_scale(m.transverse,std::sin(theta)));
            const auto v=dimension_scale(frame.silhouette(t,m.transverse),side);
            const auto y=dimension_dot(v,m.transverse),z=dimension_dot(v,depth);
            const auto a=R?R*std::sin(theta):std::lerp(-m.rim_reach(0,y,z),m.rim_reach(1,y,z),u);
            const auto p=dimension_add(m.midpoint,dimension_add(dimension_scale(m.tangent,a),
                dimension_scale(m.transverse,R*(1.-std::cos(theta)))));
            shape<<project(dimension_add(p,v));
        }
        return shape;
    }
    if(!m.manual&&m.has_copes()){
        using namespace kernel;
        const double half=.5*m.settings.width();
        for(int e:{1,0}){
            const int count=m.second_cut[e]||m.circular_cut[e]||(!m.copes[e].empty()&&m.copes[e].front().radius)?24:1;
            for(int j=0;j<=count;++j){
                const double across=(e?1.:-1.)*std::lerp(-half,half,double(j)/count);
                const double axial=(e?1.:-1.)*m.rim_reach(e,across,0.);
                shape<<project(dimension_add(m.midpoint,dimension_add(
                    dimension_scale(m.transverse,across),dimension_scale(m.tangent,axial))));
            }
        }
    }else for(const auto& v:m.outline)shape<<project(v);
    return shape;
}

class PlanView final : public QWidget {
public:
    fr::Layout graph;
    std::vector<fr::Member> members;
    std::map<std::size_t,fr::Member> trimmed;
    std::map<std::string,fr::Member> elbows;
    std::map<std::size_t,std::string> elbow_at;
    std::map<std::size_t,double> shortages;
    std::map<int,std::vector<fr::Point>> stock_joints;
    std::vector<fr::FlangeLayer> layers;
    std::map<std::size_t,std::vector<fr::Member>> tails;
    double pipe_length(std::size_t i)const{
        double length=displayed(i).blank_mm();
        if(tails.contains(i))for(const auto& part:tails.at(i))length+=part.blank_mm();
        return length;
    }
    void clear_elbows(){layers.clear();tails.clear();trimmed.clear();elbows.clear();elbow_at.clear();shortages.clear();}
    QString shortage(std::size_t i)const{
        const auto d=shortages.at(i);
        return (d>0.?QString("−"):QString{})+QLocale().toString(d,'g',8)+" mm";
    }
    template<class Map>
    auto set_outlines(std::size_t i,const Map& map,const PlanProjection& frame)const{
        using namespace kernel::sheet_material;
        std::vector<QPolygonF> shapes;
        if(tails.contains(i))for(const auto& part:tails.at(i))shapes.push_back(plan_outline(part,map,frame));
        for(const auto& layer:layers)if(layer.run==i){
            const auto& a=layer.position;
            const auto& m=members[i];
            const auto v=mul(frame.tube_chain?frame.silhouette(m.tangent,m.transverse):m.transverse,.5*a.width);
            shapes.push_back(QPolygonF{map(add(a.first,v)),map(add(a.last,v)),map(sub(a.last,v)),map(sub(a.first,v))});
        }
        return shapes;
    }
    const fr::Member& displayed(std::size_t i)const{
        const auto it=trimmed.find(i);
        return it==trimmed.end()?members.at(i):it->second;
    }
    std::map<int,QPointF> marks;
    int selected=-1,active=-1;
    bool node_mode=false;
    // A row selects the height grip. The joint owns the whole preview.
    const fr::Node* selected_node()const{return node_mode?&graph.nodes.at(active):nullptr;}
    struct Pick { QRectF label; QPainterPath shape; };
    std::vector<Pick> picks;
    std::map<int,int> copies;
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
        const auto include=[&](const fr::Member& m){
            if(project.tube_chain)box|=plan_outline(m,project,project).boundingRect();
            else for(auto v:m.outline)box|=QRectF(project(v),QSizeF(.01,.01));
        };
        for(const auto& m:members)include(m);
        for(const auto& [id,bend]:elbows)include(bend);
        for(const auto& [i,parts]:tails)for(const auto& shape:set_outlines(i,project,project))box|=shape.boundingRect();
        for(auto& n:graph.nodes)box|=QRectF(project(n.location),QSizeF(.01,.01));
        if(members.empty())for(const auto& l:graph.lines)if(l.arc.sweep||l.spline)
            for(auto v:preview_axis(l))box|=QRectF(project(v),QSizeF(.01,.01));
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
        if(members.empty()){
            for(int i=0;i<int(graph.lines.size());++i){
                const auto& line=graph.lines[i];
                QPainterPath path(map(line.a));
                for(auto v:preview_axis(line))path.lineTo(map(v));
                p.setPen(QPen(i==selected?color:palette().text().color(),i==selected?2.:1.));
                p.drawPath(path);
                const auto text=position_number(i);
                const auto middle=line.spline?line.spline->display[line.spline->display.size()/2].point:workspace::truss::on_path(line.a,line.b,line.arc,.5);
                const auto at=label_point(i,map(middle))+QPointF(5,-5);
                p.drawText(at,text);
                QPainterPathStroker stroke;stroke.setWidth(2.);
                picks.push_back({QRectF(p.fontMetrics().boundingRect(text)).translated(at).adjusted(-3,-3,3,3),
                    stroke.createStroke(path)});
            }
        }
        const auto* node=selected_node();
        p.setPen(QPen(color,1.5));
        for(const auto& [id,bend]:elbows)p.drawPolygon(plan_outline(bend,map,project));
        for(int i=0;i<int(members.size());++i){
            const auto& m=displayed(i);
            const bool lit=node?std::ranges::find(node->sources,std::size_t(i))!=node->sources.end():i==selected;
            const bool clash=shortages.contains(i);
            const bool inactive=graph.inactive.contains(i);
            const auto ink=clash?QColor("#e87447"):lit?color:inactive?suppressed_member_color:
                m.manual?QColor("#e87447"):palette().text().color();
            p.setPen(QPen(ink,lit?2.:1.));
            const auto shape=plan_outline(m,map,project);
            QPainterPath path;path.addPolygon(shape);path.closeSubpath();
            if(!clash){
                p.drawPolygon(shape);
                for(const auto& other:set_outlines(i,map,project)){
                    p.drawPolygon(other);path.addPolygon(other);path.closeSubpath();
                }
            }
            auto centre=label_point(i,map(m.midpoint));
            if(auto it=stock_joints.find(i);it!=stock_joints.end()){
                p.save();p.setBrush(inactive?ink:color);p.setPen(palette().base().color());
                for(const auto& joint:it->second){
                    const auto at=map(joint);
                    p.drawEllipse(at,4.,4.);
                    if(QLineF(at,centre).length()<20.)centre+=QPointF(0.,-18.);
                }
                p.restore();
            }
            auto text=position_number(i);
            if(clash)text+="  "+shortage(i);
            if(copies.contains(i))text+=" ← "+position_number(copies.at(i));
            const auto w=std::max(30,p.fontMetrics().horizontalAdvance(text)+8);
            const QRectF label(centre-QPointF(w*.5,10),QSizeF(w,20));
            p.fillRect(label,palette().base());
            p.drawText(label,Qt::AlignCenter,text);
            path.setFillRule(Qt::WindingFill);
            picks.push_back({label,path});
        }
        if(graph.independent)return;
        for(int i=0;i<int(graph.nodes.size());++i){
            if(graph.nodes[i].kind==Joint::Free&&graph.nodes[i].sources.size()!=1)continue;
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
                const auto& m=plan.displayed(i);
                const auto& s=m.settings;
                const double width=s.width();
                radius=std::max(radius,1.8*width+node.gap_mm);
            }
            const auto it=plan.elbow_at.find(plan.active);
            const auto* bend=it==plan.elbow_at.end()?nullptr:&plan.elbows.at(it->second);
            if(bend)for(auto v:bend->outline){
                const auto p=project(v);
                radius=std::max(radius,1.35*std::hypot(p.x(),p.y()));
            }
            const auto scale=std::min(width(),height())/(2.*radius);
            if(bend){
                p.setPen(QPen(color,2.));
                p.drawPolygon(plan_outline(*bend,[&](auto v){return centre+project(v)*scale;},project));
            }
            for(auto i:node.sources){
                const auto& m=plan.displayed(i);
                const auto shape=plan_outline(m,[&](auto v){return centre+project(v)*scale;},project);
                const bool clash=plan.shortages.contains(i);
                const auto ink=m.manual||clash?QColor("#e87447"):color;
                p.setPen(QPen(ink,int(i)==plan.selected?2.5:1.5));
                if(!clash)p.drawPolygon(shape);
                const auto& line=plan.graph.lines[i];
                const bool last=m.position.last==std::size_t(plan.active);
                const auto ray=fr::path_tangent(line,last?1.:0.);
                auto dir=project(kernel::dimension_add(node.location,kernel::dimension_scale(ray,last?-1.:1.)));
                dir/=std::hypot(dir.x(),dir.y());
                const auto at=centre+dir*(radius*scale*.72);
                const QRectF label(at-QPointF(15,10),QSizeF(30,20));
                p.fillRect(label,palette().base());
                p.drawText(label,Qt::AlignCenter,position_number(int(i)));
            }
            p.setPen(QPen(color,1.5));
            p.drawEllipse(centre,3.,3.);
        }else{
            if(plan.shortages.contains(plan.selected)){
                p.setPen(QColor("#e87447"));
                p.drawText(rect(),Qt::AlignCenter,position_number(plan.selected)+"  "+plan.shortage(plan.selected));
                return;
            }
            const auto& m=plan.displayed(plan.selected);
            PlanProjection project(plan.graph,m.midpoint);
            if(!m.bend_radius_mm){project.x=m.tangent;project.y=m.transverse;}
            auto outline=plan_outline(m,project,project);
            auto others=plan.set_outlines(plan.selected,project,project);
            auto box=outline.boundingRect();
            for(const auto& other:others)box|=other.boundingRect();
            if(box.isEmpty())return;
            const auto factor=std::min((width()-56.)/box.width(),(height()-(m.bend_radius_mm?56.:24.))/box.height());
            for(auto& q:outline)q=centre+(q-box.center())*factor;
            p.setPen(QPen(color,1.5));
            p.drawPolygon(outline);
            auto bounds=outline.boundingRect();
            for(auto& other:others){
                for(auto& q:other)q=centre+(q-box.center())*factor;
                p.drawPolygon(other);bounds|=other.boundingRect();
            }
            p.setPen(palette().text().color());
            if(m.bend_radius_mm){
                // Keep the overview orientation and follow the actual cut ends,
                // including clockwise input and arcs greater than a half-turn.
                const int n=int(outline.size()/2);
                for(int end:{0,1}){
                    const int j=end?n-1:0;
                    const auto mid=[&](int i){return (outline[i]+outline[2*n-1-i])*.5;};
                    auto out=mid(j)-mid(end?j-1:j+1);
                    const auto length=std::hypot(out.x(),out.y());
                    if(length>1.e-9)out*=15./length;
                    const QRectF label(mid(j)+out-QPointF(9,10),QSizeF(18,20));
                    p.fillRect(label,palette().base());
                    p.drawText(label,Qt::AlignCenter,QString::number(end+1));
                }
                return;
            }
            p.drawText(QRectF(bounds.left()-26,centre.y()-10,22,20),Qt::AlignCenter,"1");
            p.drawText(QRectF(bounds.right()+4,centre.y()-10,22,20),Qt::AlignCenter,"2");
        }
    }
};

// EN outer dimensions from tools/data/stock-sections.json. The nominal
// number alone is not the height, e.g. HEA 100 is 96 mm high. Enumerate
// available files per family without opening hundreds of native documents.
void load_sections(const FileManagerPreferences& preferences,fr::StockPaths& paths,std::vector<fr::Section>* choices=nullptr){
    struct Size {int nominal;double h,b;};
    struct Series {const char* path;const char* code;std::initializer_list<Size> sizes;};
    static const Series rolled[]={
        {"11-I-SECTIONS/01-IPN","IPN",{
            {80,80,42},{100,100,50},{120,120,58},{140,140,66},{160,160,74},{180,180,82},
            {200,200,90},{220,220,98},{240,240,106},{260,260,113},{300,300,125},{360,360,143},
            {400,400,155},{450,450,170},{500,500,185},}},
        {"11-I-SECTIONS/02-IPE","IPE",{
            {80,80,46},{100,100,55},{120,120,64},{140,140,73},{160,160,82},{180,180,91},
            {200,200,100},{220,220,110},{240,240,120},{270,270,135},{300,300,150},{330,330,160},
            {360,360,170},{400,400,180},{450,450,190},{500,500,200},{550,550,210},{600,600,220},}},
        {"11-I-SECTIONS/03-HEA","HEA",{
            {100,96,100},{120,114,120},{140,133,140},{160,152,160},{180,171,180},{200,190,200},
            {220,210,220},{240,230,240},{260,250,260},{280,270,280},{300,290,300},{320,310,300},
            {340,330,300},{360,350,300},{400,390,300},{450,440,300},{500,490,300},{550,540,300},
            {600,590,300},{650,640,300},{700,690,300},{900,890,300},}},
        {"11-I-SECTIONS/04-HEB","HEB",{
            {100,100,100},{120,120,120},{140,140,140},{160,160,160},{180,180,180},{200,200,200},
            {220,220,220},{240,240,240},{260,260,260},{280,280,280},{300,300,300},{320,320,300},
            {340,340,300},{360,360,300},{400,400,300},{450,450,300},{500,500,300},{550,550,300},
            {600,600,300},{650,650,300},{700,700,300},{800,800,300},}},
        {"11-I-SECTIONS/05-HEM","HEM",{
            {140,160,146},{160,180,166},{300,340,310},{500,524,306},{550,572,306},}},
        {"12-U-SECTIONS/01-UPN","UPN",{
            {30,30,33},{40,40,35},{50,50,38},{60,60,30},{65,65,42},{80,80,45},
            {100,100,50},{120,120,55},{140,140,60},{160,160,65},{180,180,70},{200,200,75},
            {220,220,80},{240,240,85},{260,260,90},{280,280,95},{300,300,100},{320,320,100},
            {400,400,110},}},
        {"12-U-SECTIONS/02-UPE","UPE",{
            {80,80,50},{100,100,55},{120,120,60},{160,160,70},{180,180,75},{200,200,80},
            {220,220,85},{240,240,90},{270,270,95},{300,300,100},}},
        {"15-TEE","T",{
            {20,20,20},{25,25,25},{30,30,30},{35,35,35},{40,40,40},{50,50,50},
            {60,60,60},{70,70,70},{80,80,80},{100,100,100},}},
    };
    const QRegularExpression pattern("^(SHS|RHS|EA|UA)-(?:EN10219-2|EN10056-1)-([0-9.]+)x([0-9.]+)x([0-9.]+)-L200[.]prtz$");
    for(const auto& source:preferences.sources)if(source.enabled&&source.id=="engineering_tables"&&!source.resolved_path.isEmpty()){
        const QDir root(QDir(source.resolved_path).filePath("15-SEMI-FINISHED"));
        const auto elbowFile=QDir(source.resolved_path).filePath(
            "12-PIPES-VALVES/01-HEATING/02-ELBOWS/ELB-EN10253-1-3D-generated.prtz");
        if(QFileInfo::exists(elbowFile))paths.emplace(fr::elbow_series,std::filesystem::path(elbowFile.toStdU16String()));
        const auto fitting=[&](const std::string& series,const QString& sub){
            const auto file=QDir(source.resolved_path).filePath("12-PIPES-VALVES/01-HEATING/"+sub+"/"+
                QString::fromStdString(series)+"-generated.prtz");
            if(QFileInfo::exists(file))paths.emplace(series,std::filesystem::path(file.toStdU16String()));
        };
        fitting(fr::gasket_series,"04-GASKETS");
        for(int holes:fr::drilling_options)fitting(fr::flange_series(holes),"03-FLANGES");
        const auto add=[&](const QString& name,const QString& path,double height,double breadth){
            auto label=name.toStdString();
            if(paths.emplace(label,std::filesystem::path(path.toStdU16String())).second&&choices)
                choices->push_back({label,height,breadth});
        };
        for(const auto& folder:{"16-HOLLOW-SECTIONS/01-SHS","16-HOLLOW-SECTIONS/02-RHS",
                                "09-ANGLES/01-EQUAL-L","09-ANGLES/02-UNEQUAL-L"}){
            QDir dir(root.filePath(folder));
            for(const auto& name:dir.entryList({"*.prtz"},QDir::Files,QDir::Name)){
                const auto m=pattern.match(name);
                if(!m.hasMatch())continue;
                const double h=m.captured(2).toDouble(),b=m.captured(3).toDouble(),t=m.captured(4).toDouble();
                if(std::min(h,b)<=(m.captured(1).endsWith("HS")?2*t:t)||t<=0.)continue;
                add(QString("%1 %2×%3×%4").arg(m.captured(1)).arg(h).arg(b).arg(t),dir.absoluteFilePath(name),h,b);
            }
        }
        for(auto tube:fr::tube_families){
            const auto code=QString::fromLatin1(tube.data(),qsizetype(tube.size()));
            const auto path=root.filePath("08-TUBES/"+code+"-generated.prtz");
            if(!QFileInfo::exists(path))continue;
            try{
                const auto part=document::PartDocument::load(std::filesystem::path(path.toStdU16String()));
                const auto table=document::parse_family_table(part.family_table);
                for(const auto& row:table.instances){
                    const auto name=QString::fromStdString(row.name);
                    const double d=name.section('x',0,0).toDouble(),t=name.section('x',1,1).toDouble();
                    if(t>0.&&d>2.*t)add(code.section('/',1)+" "+name,path,d,d);
                }
            }catch(const std::exception&){continue;} // Unavailable families do not disable unrelated stock.
        }
        for(const auto& series:rolled){
            QDir dir(root.filePath(series.path));
            const auto files=dir.entryList({"*.prtz"},QDir::Files);
            const auto code=QString::fromLatin1(series.code);
            for(const auto& size:series.sizes){
                const auto name=code+(code=="T"?"-EN10055-":"-EN10365-")+QString("%1-L200.prtz").arg(size.nominal,3,10,QChar('0'));
                if(files.contains(name))add(code+" "+QString::number(size.nominal),dir.absoluteFilePath(name),size.h,size.b);
            }
        }
    }
}

// Keep the initial pointer offset from the midpoint grip throughout the drag.
struct HeightDrag final : QObject {
    QPointer<QDoubleSpinBox> field;
    fr::Member original;
    fr::Point origin,axis;
    double initial{};
    bool cancelled{};

    explicit HeightDrag(QObject* parent):QObject(parent){}
    std::optional<double> coordinate(const viewer::MeshView& scene)const{
        using namespace kernel;
        const auto ray=scene.ray_at(scene.last_pointer_position());
        if(!ray)return {};
        const auto d=dimension_unit(ray->second);
        const auto projected=dimension_sub(axis,dimension_scale(d,dimension_dot(axis,d)));
        const auto denominator=dimension_dot(projected,projected);
        if(denominator<1.e-4)return {}; // No reliable depth motion looking along the normal.
        return dimension_dot(dimension_sub(ray->first,origin),projected)/denominator;
    }
    void begin(const viewer::MeshView& scene,QDoubleSpinBox* input,const fr::Member& member){
        if(!input||scene.extent_manipulators().empty())return;
        const auto& handle=scene.extent_manipulators().front();
        origin=handle.origin;axis=kernel::dimension_unit(handle.direction);
        const auto start=coordinate(scene);
        if(!start)return;
        field=input;original=member;initial=*start;cancelled=false;
        qApp->installEventFilter(this);
    }
    void move(const viewer::MeshView& scene){
        if(!field||cancelled)return;
        if(const auto current=coordinate(scene);current&&std::isfinite(*current))
            field->setValue(original.settings.height_offset_mm+(*current-initial));
    }
    bool eventFilter(QObject*,QEvent* event)override{
        if(field&&event->type()==QEvent::KeyPress&&static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape){
            cancelled=true;
            field->setValue(original.settings.height_offset_mm);
            event->accept();
            return true;
        }
        return false;
    }
    void end(){
        qApp->removeEventFilter(this);
        field.clear();
    }
};
class FrameDialog final : public ui::PropertiesSubWindow, private fr::Draft {
    const ApplicationSettings& settings;
    std::function<FileManagerNativeParameters(const QString&)> parameters;
    std::map<std::string,fr::SketchSource> inputs;
    std::map<std::pair<std::string,std::string>,std::string> pick_ids;
    std::set<std::string> inspected;
    std::string last_pick;
    int active{};
    QTableWidget* references=new QTableWidget(0,4);
    QLabel* mixed=new QLabel;
    std::vector<fr::Section> stock;
    std::vector<std::size_t> suggestions;
    QTreeWidget* tree=new QTreeWidget;
    QTreeWidgetItem *segments=new QTreeWidgetItem(tree),*nodes=new QTreeWidgetItem(tree);
    PlanView* view=new PlanView;
    SelectionDetail* detail=new SelectionDetail(*view);
    QTableWidget* rows=new QTableWidget;
    QTabWidget* modes=new QTabWidget;
    QLabel* status=new QLabel;
    QComboBox *whole_section=new QComboBox,*profile=new QComboBox;
    QTableWidget* editor_rows=new QTableWidget;
    QWidget* section_tools=new QWidget;
    QLabel* section_name=new QLabel;
    QLabel* selection_title=new QLabel;
    QCheckBox* whole_turn=new QCheckBox(tr("Rotate 90°"));
    QPushButton* all=new QPushButton(tr("Assign to all"));
    QPushButton* back=new QPushButton(tr("Back to overview"));
    QPushButton* fit_all=new QPushButton(tr("Up to nearest face"));
    QPushButton* fit_one=new QPushButton(tr("Up to nearest face"));
    QPushButton* find_matches=new QPushButton(tr("Find matches"));
    QPushButton* accept_pairs=new QPushButton(tr("Use matches"));
    HeightDrag* drag=new HeightDrag(this);
    bool busy{};
    using Commit=std::function<void(assembly::FrameDefinition,std::span<const fr::Member>,const fr::StockPaths&,int,const fr::Activities&,workspace::ModelingConfirmation&)>;
    static constexpr int active_column=10,editor_active_column=9;
    fr::Activities initial_activity,activity;
    std::set<std::pair<std::string,int>> standard_ends;
    workspace::ModelingConfirmation confirmation;
    Commit commit;
    fr::StockPaths paths;
    bool missing{};
    QComboBox* division{};
    QDoubleSpinBox *minimum_length{},*maximum_length{};
    QMenu* fittings{};
    std::function<fr::StationPorts(const std::string&)> read_ports;
    std::map<std::string,fr::StationPorts> port_cache;
    std::vector<assembly::RouteStation> stations;
    QWidget *station_box{};
    QComboBox *station_item{},*station_end{},*station_port{};
    QCheckBox* station_on{};
    QDoubleSpinBox *station_distance{},*station_roll{};
    const fr::StationPorts& ports_of(const std::string& id){
        auto it=port_cache.find(id);
        if(it==port_cache.end())it=port_cache.emplace(id,read_ports(id)).first;
        return it->second;
    }
    const assembly::FramePosition& selected_run()const{
        return cached.at(key(view->graph.lines[view->members.at(view->selected).position.source]));
    }
    void update_stations(bool available){
        if(!station_box||!fittings)return;
        QScopedValueRollback guard(busy,true);
        const auto selected_id=station_item->currentData();
        station_item->clear();
        for(auto* a:fittings->actions())if(a->isChecked())station_item->addItem(a->text(),a->data());
        station_box->setVisible(available&&station_item->count()>0);
        if(!available||!station_item->count())return;
        station_item->setCurrentIndex(std::max(0,station_item->findData(selected_id)));
        const auto id=station_item->currentData().toString().toStdString();
        const auto& run=selected_run();
        const auto it=std::ranges::find(stations,id,&assembly::RouteStation::occurrence);
        const bool positioned=it!=stations.end()&&it->run==run.occurrence;
        station_on->setChecked(positioned);
        station_port->clear();
        bool available_ports=false;
        try{
            const auto& ports=ports_of(id);
            for(const auto& name:ports.names)station_port->addItem(QString::fromStdString(name));
            available_ports=true;
        }catch(const std::exception&){}
        station_on->setEnabled(positioned||available_ports);
        station_on->setToolTip(available_ports?tr("Distance to the midpoint between the two ports."):
            tr("Choose a free component with two opposing ports."));
        station_port->setCurrentIndex(positioned?station_port->findText(QString::fromStdString(it->near_port)):0);
        station_end->setCurrentIndex(positioned&&run.last_point==it->endpoint?1:0);
        station_distance->setValue(positioned?it->station_mm:view->members.at(view->selected).endpoint_reach_mm);
        station_roll->setValue(positioned?it->roll_degrees:0.);
        for(auto* c:{static_cast<QWidget*>(station_end),static_cast<QWidget*>(station_port),
                     static_cast<QWidget*>(station_distance),static_cast<QWidget*>(station_roll)})
            c->setVisible(positioned);
    }
    void setup_stations(QVBoxLayout* controls){
        station_box=new QWidget;
        auto* grid=new QGridLayout(station_box);
        grid->setContentsMargins(0,0,0,0);
        station_on=new QCheckBox(tr("Position on run"));station_on->setObjectName("routePositionFitting");
        station_item=new QComboBox;station_item->setObjectName("routeStationFitting");
        station_item->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        station_item->setMinimumContentsLength(12);
        station_end=new QComboBox;station_end->setObjectName("routeStationEnd");
        station_end->addItems({tr("From start"),tr("From end")});
        station_port=new QComboBox;station_port->setObjectName("routeStationPort");
        station_port->setToolTip(tr("Port facing the selected end"));
        station_distance=new QDoubleSpinBox;station_distance->setObjectName("routeStationDistance");
        station_distance->setRange(0.,1.e6);station_distance->setSuffix(" mm");
        station_distance->setToolTip(tr("Distance to the midpoint between the two ports."));
        station_roll=new QDoubleSpinBox;station_roll->setObjectName("routeStationRoll");
        station_roll->setRange(-360.,360.);station_roll->setSuffix("°");
        for(auto* spin:{station_distance,station_roll}){spin->setDecimals(4);spin->setKeyboardTracking(false);}
        grid->addWidget(station_on,0,0);grid->addWidget(station_item,0,1);
        grid->addWidget(station_end,1,0);grid->addWidget(station_distance,1,1);
        grid->addWidget(station_port,2,0);grid->addWidget(station_roll,2,1);
        controls->addWidget(station_box);station_box->hide();
        connect(station_item,&QComboBox::activated,this,[this]{if(!busy)update_stations(true);});
        const auto edit=[this]{
            if(busy||view->selected<0)return;
            const auto id=station_item->currentData().toString().toStdString();
            auto it=std::ranges::find(stations,id,&assembly::RouteStation::occurrence);
            if(!station_on->isChecked()){
                if(it!=stations.end())stations.erase(it);
            }else{
                const auto& run=selected_run();
                const int port=station_port->currentIndex();
                if(port<0||station_port->count()!=2)return;
                if(it==stations.end()){stations.emplace_back();it=std::prev(stations.end());}
                *it={run.occurrence,station_end->currentIndex()?run.last_point:run.first_point,id,
                    station_port->itemText(port).toStdString(),station_port->itemText(1-port).toStdString(),
                    station_distance->value(),station_roll->value()};
            }
            confirmation.clear();calculate();
        };
        connect(station_on,&QCheckBox::clicked,this,edit);
        for(auto* box:{station_end,station_port})connect(box,&QComboBox::activated,this,edit);
        for(auto* spin:{station_distance,station_roll})connect(spin,&QDoubleSpinBox::valueChanged,this,edit);
    }
    QCheckBox* elbow{};
    QCheckBox* open_tees{};
    QPushButton *remove_orphans{},*remove_orphan_sets{};
    std::vector<assembly::RouteElbow> bends;
    std::vector<assembly::RouteFlangeSet> flange_sets;
    std::optional<fr::FlangeCatalogue> flange_sizes;
    std::map<std::string,std::filesystem::file_time_type> flange_stamps;
    const auto& flange_catalogue(){
        decltype(flange_stamps) stamps;
        for(const auto& [id,path]:paths)if(id.starts_with("FL-")||id==fr::gasket_series)
            stamps[id]=std::filesystem::last_write_time(path);
        if(!flange_sizes||stamps!=flange_stamps){
            flange_sizes=fr::flange_catalogue(paths);
            flange_stamps=std::move(stamps);
        }
        return *flange_sizes;
    }
    std::optional<std::array<std::string,2>> elbow_key(const fr::Node& node)const{
        if(!original.route||node.sources.size()!=2||node.kind!=Joint::Mitre||view->graph.independent)return {};
        for(auto i:node.sources)if(view->graph.lines[i].arc.sweep)return {};
        const auto index=std::size_t(&node-view->graph.nodes.data());
        const auto ends=supports(view->graph,index);
        if(ends.size()!=2)return {};
        return std::array{ends[0],ends[1]};
    }
    bool missing_elbow(const assembly::RouteElbow& e)const{
        return std::ranges::none_of(view->graph.nodes,[&](const auto& n){return elbow_key(n)==e.ends;});
    }
    bool missing_set(const assembly::RouteFlangeSet& s)const{
        return std::ranges::none_of(view->graph.lines,[&](const auto& line){
            return cached.at(key(line)).occurrence==s.run;
        });
    }
    std::optional<document::PartDocument> elbow_stock;
    std::filesystem::file_time_type elbow_stamp{};
    QString elbow_error;
    void preview_elbows(){
        view->clear_elbows();elbow_error.clear();
        if((bends.empty()&&flange_sets.empty()&&stations.empty())||view->members.empty())return;
        try{
            if(!bends.empty()){
                const auto& file=paths.at(fr::elbow_series);
                const auto stamp=std::filesystem::last_write_time(file);
                if(!elbow_stock||elbow_stamp!=stamp){
                    elbow_stock=document::PartDocument::load(file);
                    elbow_stamp=stamp;
                }
            }
            remember(view->graph);
            int errors=0;
            auto input=definition(view->graph,view->members,errors);
            input.route->elbows=bends;
            fr::Fittings seats;
            if(!stations.empty()){
                input.route->stations=stations;
                input.route->included.clear();
                for(const auto& s:stations)input.route->included.push_back(s.occurrence);
                fr::design_stations(input,view->members,seats,[this](const std::string& id){return ports_of(id);});
            }
            std::vector<assembly::FramePosition> arcs;
            if(!bends.empty())arcs=fr::design_elbows(input,view->members,*elbow_stock,seats);
            if(!flange_sets.empty()){
                input.route->flange_sets=flange_sets;
                view->layers=fr::design_flange_sets(input,view->members,flange_catalogue(),seats);
            }
            auto analysis=fr::inspect_seats(view->members,seats);
            view->shortages=std::move(analysis.shortages);
            if(!view->shortages.empty()){
                const auto [row,missing]=*view->shortages.begin();
                elbow_error=elbow_message(fr::FittingClearanceError(row,missing));
            }
            for(std::size_t i=0;i<analysis.cuts.size();++i){
                const auto& cuts=analysis.cuts[i];
                if(cuts.empty())continue;
                const auto& m=view->members[i];
                for(const auto& cut:cuts)if(std::ranges::any_of(bends,[&](const auto& b){return b.occurrence==cut.fitting;}))
                    view->elbow_at[cut.start?m.position.first:m.position.last]=cut.fitting;
                if(view->shortages.contains(i))continue;
                double start=-m.reach_mm[0];
                bool first=true;
                const auto span=[&](double finish,bool last){
                    auto piece=fr::stock_piece(m,start,finish,first,last);
                    std::swap(piece.outline.at(2),piece.outline.at(3));
                    if(view->trimmed.contains(i))view->tails[i].push_back(std::move(piece));
                    else view->trimmed.emplace(i,std::move(piece));
                };
                for(const auto& cut:cuts){
                    if(cut.start){start=cut.station;first=false;}
                    else span(cut.station,false);
                }
                if(cuts.back().start)span(m.reach_mm[1],true);
            }
            for(const auto& p:arcs)view->elbows.emplace(p.occurrence,fr::elbow_member(p));
        }catch(const std::exception& e){
            view->clear_elbows();
            elbow_error=elbow_message(e);
        }
    }
    bool submit() override{
        if(missing){show_submission_error(tr("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent."));return false;}
        if(view->graph.lines.empty()||stock.empty()){show_submission_error(status->text());return false;}
        if(defaults.section.stock.empty()){show_submission_error(tr("Choose a section from Engineering Tables"));return false;}
        remember(view->graph);
        if(view->members.empty())view->members=solve_members(view->graph);
        const auto& members=view->members;
        int errors=0;
        auto frame=definition(view->graph,members,errors);
        for(const auto& p:frame.positions)if(!paths.contains(p.section))++errors;
        if(frame.route){
            const auto limit=[](const QDoubleSpinBox* box)->std::optional<double>{
                if(box->value()==box->minimum())return {};
                return box->value();
            };
            frame.route->elbows=bends;
            frame.route->flange_sets=flange_sets;
            frame.route->stations=stations;
            frame.route->included.clear();
            for(auto* action:fittings->actions())if(action->isChecked())
                frame.route->included.push_back(action->data().toString().toStdString());
            std::ranges::sort(frame.route->included);
            frame.route->minimum_mm=limit(minimum_length);
            frame.route->maximum_mm=limit(maximum_length);
            frame.route->open_tees=open_tees->isChecked();
        }
        if(division){
            frame.division.reset();
            if(division->currentIndex())frame.division.emplace().equal=division->currentIndex()==1;
        }
        fr::Activities changes;
        for(const auto& p:frame.positions){
            const auto state=activity.contains(p.occurrence)?activity.at(p.occurrence):fr::Activity::Active;
            const auto was=initial_activity.contains(p.occurrence)?initial_activity.at(p.occurrence):fr::Activity::Active;
            if(state!=was)changes.emplace(p.occurrence,state);
        }
        if(frame==original&&!errors&&changes.empty())return true;
        try{commit(std::move(frame),members,paths,errors,changes,confirmation);return true;}
        catch(const std::exception& e){
            qWarning()<<"Frame structure:"<<e.what();
            const std::string_view error(e.what());
            const auto reason=errors?tr("Positions to review: %1").arg(errors):
                dynamic_cast<const fr::FittingClearanceError*>(&e)||error=="No matching elbow."||error=="No matching flange set."?elbow_message(e):
                error=="Unmatched fitting ports."?tr("Check the selected components. Each port must match a single straight run."):
                error=="Invalid tee opening."?tr("Check the tee position and bore. The opening must fit within one straight pipe and must not exceed its bore."):
                error=="No feasible stock lengths."?tr("The run cannot be divided within the stock length limits."):
                error=="Frame source changed."?tr("Frame source changed."):
                error=="Save the assembly first."?tr("Save the assembly first."):
                tr("Cannot create frame parts. Check the sections, cuts and output folder.");
            show_submission_error(confirmation.failure().empty()?reason:
                tr("Calculation failed: %1\nPress OK again to save this unchanged definition as unresolved, or Cancel to discard it.").arg(reason));
            return false;
        }
    }
    void variants(QComboBox* box,const QString& name,bool notify=false){
        const auto family=name.section(' ',0,0);
        QSignalBlocker block(box);
        if(box->property("series").toString()!=family){
            box->clear();
            box->setProperty("series",family);
            for(int i=0;i<int(stock.size());++i){
                const auto text=QString::fromStdString(stock[i].stock);
                if(text.section(' ',0,0)==family)box->addItem(text,i);
            }
        }
        box->setEnabled(box->count()>0);
        const auto index=box->findText(name);
        box->setCurrentIndex(notify?-1:index);
        if(notify){block.unblock();box->setCurrentIndex(index);}
    }
    // The shared browser supplies catalogue navigation, previews and metadata.
    // Accept only the actual factory stock paths loaded by this frame.
    void browse_section(QComboBox* target,int row=-1){
        if(!isEnabled()||paths.empty())return;
        const auto initial=row<0?target->currentText():stock_name(view->members.at(row).settings);
        const auto it=paths.find(initial.toStdString());
        QString folder;
        if(it!=paths.end())folder=QString::fromStdU16String(it->second.parent_path().u16string());
        else for(const auto& source:settings.file_manager.sources)
            if(source.enabled&&source.id=="engineering_tables"&&!source.resolved_path.isEmpty()){
                folder=QDir(source.resolved_path).filePath("15-SEMI-FINISHED");break;
            }
        auto* picker=ComponentFileDialog::source_picker(settings,folder,parentWidget(),
            tr("Choose a section from Engineering Tables"),parameters);
        picker->setObjectName("frameStockPicker");
        picker->browser()->navigate(folder,false);
        const auto index_of=[this](const QString& path){
            if(path.isEmpty())return -1;
            const QFileInfo choice(path);
            for(const auto& [name,source]:paths)
                if(choice==QFileInfo(QString::fromStdU16String(source.u16string())))
                    return int(std::ranges::find(stock,name,&fr::Section::stock)-stock.begin());
            return -1;
        };
        picker->browser()->component_selection_changed=[picker,index_of](const QString& path){
            picker->buttons()->button(QDialogButtonBox::Ok)->setEnabled(index_of(path)>=0);
        };
        setEnabled(false);
        connect(picker,&QDialog::finished,this,[this](int){setEnabled(true);raise();});
        connect(picker,&QDialog::accepted,this,[this,picker,target,row,index_of]{
            const int index=index_of(picker->selected_file());
            if(index<0)return;
            if(row<0)variants(target,QString::fromStdString(stock.at(index).stock),true);
            else assign_section(row,index);
        });
        connect(this,&QObject::destroyed,picker,&QWidget::close);
        picker->show();
    }
    void assign_section(int row,int index){
        const auto& m=view->members.at(row);
        if(m.settings.section.stock==stock.at(index).stock)return;
        auto s=m.settings;s.section=stock.at(index);
        edits[m.position]=std::move(s);
        prefer_section_cuts(row);
        calculate();
        if(modes->currentIndex()==0&&selection_changed)selection_changed();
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
            indicator->setToolTip(filled?tr("Remove this source from the selection."):original.route?tr("Select a sketch or a 3D curve in the tree or the 3D view."):tr("Select a sketch in the tree or click its line or arc in the 3D view."));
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
        qDeleteAll(segments->takeChildren());qDeleteAll(nodes->takeChildren());
        confirmation.clear();show_submission_error({});
        remember(view->graph);missing=false;
        edits.clear();pairs.clear();suggestions.clear();
        view->selected=-1;view->node_mode=false;modes->setCurrentIndex(0);rows->setRowCount(0);
        view->marks.clear();view->picks.clear();view->copies.clear();
        fit_all->hide();fit_one->hide();
        view->graph={};view->members.clear();view->clear_elbows();view->active=-1;
        std::vector<fr::Line> lines;
        bool local=false,skeleton=false;
        for(const auto& id:selected){
            const auto found=inputs.find(id);
            if(found==inputs.end()){missing=true;continue;}
            const auto& sk=found->second;
            if(sk.lines.front().source.occurrence.empty())local=true;else skeleton=true;
            lines.insert(lines.end(),sk.lines.begin(),sk.lines.end());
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
        if(!lines.empty()){
            try{view->graph=fr::prepare(lines,original.route.has_value());}
            catch(const std::invalid_argument&){}
        }
        for(int i=0;i<int(view->graph.lines.size());++i){
            const auto& line=view->graph.lines[i];
            const auto name=line.spline?tr("Spline %1"):line.arc.sweep?tr("Arc %1"):tr("Line %1");
            auto* item=new QTreeWidgetItem(segments,{name.arg(position_number(i))+"  ·  "+
                QLocale().toString(fr::path_length(line),'f',2)+" mm"});
            item->setData(0,Qt::UserRole,item->text(0));
            item->setToolTip(0,QString::fromStdString(inputs.at(line.source.sketch).name));
        }
        restore(view->graph,activity);
        if(remove_orphan_sets)remove_orphan_sets->setVisible(std::ranges::any_of(flange_sets,[&](const auto& s){return missing_set(s);}));
        if(remove_orphans)remove_orphans->setVisible(std::ranges::any_of(bends,[&](const auto& e){return missing_elbow(e);}));
        populate_nodes();
        const bool ok=!view->graph.lines.empty();
        const bool ready=ok&&!stock.empty()&&!defaults.section.stock.empty();
        all->setEnabled(ready);
        find_matches->setEnabled(ready);
        accept_pairs->setEnabled(false);
        back->hide();rows->hide();editor_rows->hide();
        segments->setExpanded(true);nodes->setExpanded(true);
        modes->setTabEnabled(1,ready);
        if(ok){
            if(ready){prefer_section_cuts();calculate();}
            else status->setText(tr("Choose a section from Engineering Tables"));
            network();
        }
        else{
            rows->setRowCount(0);
            status->setText(lines.empty()?(original.route?tr("Select a sketch or a 3D curve in the tree or the 3D view."):tr("Select a sketch in the tree or click its line or arc in the 3D view.")):original.route?tr("Check for overlapping runs. Keep branch junctions in one plane."):tr("Connected members must share a plane. Check for overlapping segments."));
            view->update();
        }
        if(missing)status->setText(tr("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent."));
    }
    void populate_nodes(){
        int number=0;
        nodes->setHidden(view->graph.independent);
        if(!view->graph.independent)for(int i=0;i<int(view->graph.nodes.size());++i){
            const auto& n=view->graph.nodes[i];
            if(n.kind==Joint::Free&&n.sources.size()!=1)continue;
            auto* item=new QTreeWidgetItem(nodes,{node_title(number++,n)});
            item->setData(0,Qt::UserRole,i);
            const auto& v=n.location;
            item->setToolTip(0,QString("(%1, %2, %3) mm").arg(v.x).arg(v.y).arg(v.z));
        }
    }
    // Choose the treatment when authoring a joint or changing its stock.
    // Opening an existing frame and ordinary preview refreshes keep its cuts.
    static constexpr int new_joints=-1,all_joints=-2;
    static bool box_section(const fr::Settings& s){
        return s.section.stock.starts_with("RHS ")||s.section.stock.starts_with("SHS ");
    }
    bool box_corner(const fr::Node& n)const{
        if(original.route||!fr::can_extend(view->graph,n))return false;
        for(int j:{0,1})if(!box_section(view->members.at(n.sources[j]).settings))return false;
        return true;
    }
    static bool rolled(const fr::Settings& s){
        return std::abs(std::remainder(s.angle(),90.))>1.e-9;
    }
    void prefer_section_cuts(int changed=new_joints){
        const auto& g=view->graph;
        if(original.route||g.independent||g.spatial)return;
        auto position=[&](std::size_t i){
            return fr::Position{i,g.stations[i].front(),g.stations[i].back()};
        };
        auto settings_for=[&](std::size_t i)->const fr::Settings&{
            const auto it=edits.find(position(i));
            return it==edits.end()?defaults:it->second;
        };
        for(const auto& n:g.nodes){
            if(!n.brace&&!n.through&&!n.extended)continue;
            if(changed>=0&&std::ranges::find(n.sources,std::size_t(changed))==n.sources.end())continue;
            if(changed==new_joints&&std::ranges::none_of(n.sources,[&](auto i){
                return cached.at(key(g.lines[i])).section.empty();
            }))continue;
            const auto box=[&](auto i){return !g.lines[i].arc.sweep&&box_section(settings_for(i));};
            for(auto i:n.sources){
                const bool butt=n.extended&&i!=*n.extended&&i!=n.brace;
                if(butt){
                    if(!box(i)||!box(*n.extended)||
                       (!rolled(settings_for(i))&&!rolled(settings_for(*n.extended))))continue;
                }else if((n.brace?i!=*n.brace:!n.through||i==*n.through)||
                          !std::ranges::all_of(n.sources,box))continue;
                const auto pos=position(i);
                const int end=pos.first==n.station?0:1;
                if(standard_ends.contains({cached.at(key(g.lines[i])).occurrence,end}))continue;
                auto& s=edits.try_emplace(pos,defaults).first->second;
                if(!s.profile_gap_mm[end])s.profile_gap_mm[end]=i==n.brace?n.brace_gap_mm:n.gap_mm;
            }
        }
    }
    Qt::CheckState run_state(int i)const{
        const auto& id=cached.at(key(view->graph.lines.at(i))).occurrence;
        const auto it=activity.find(id);
        if(it==activity.end())return Qt::Checked;
        return it->second==fr::Activity::Partial?Qt::PartiallyChecked:Qt::Unchecked;
    }
    void activity_cell(QTableWidget* table,int row,int i){
        const int col=table==rows?active_column:editor_active_column;
        auto* cell=table->cellWidget(row,col);
        auto* check=cell?cell->findChild<QCheckBox*>():nullptr;
        if(!check){
            check=new QCheckBox;
            check->setAccessibleName(tr("Aktivní")+" · "+tr("Profile %1").arg(position_number(i)));
            check->setToolTip(tr("Suppress or restore this member in the assembly tree. For a divided member this affects all pieces."));
            table->setCellWidget(row,col,ui::centered_cell_widget(check));
            connect(check,&QCheckBox::clicked,this,[this,i](bool on){toggle_run(i,on);});
        }
        const auto state=run_state(i);
        check->setTristate(state==Qt::PartiallyChecked);
        check->setCheckState(state);
    }
    void toggle_run(int row,bool enabled){
        if(busy)return;
        QScopedValueRollback guard(busy,true);
        const QSignalBlocker block(tree);
        // A joint may disappear. A member retains its index across reclassification.
        if(view->node_mode){
            modes->setCurrentIndex(0);
            view->node_mode=false;
            view->selected=view->active=-1;
        }
        auto& g=view->graph;
        remember(g);
        const auto& id=cached.at(key(g.lines.at(row))).occurrence;
        if(enabled)activity.erase(id);
        else activity[id]=fr::Activity::Suppressed;
        // Reuse the exact split paths and the existing table and scroll position.
        g.inactive.clear();
        fr::classify_joints(g);
        restore(g,activity);
        qDeleteAll(nodes->takeChildren());
        populate_nodes();
        view->marks.clear();view->picks.clear();
        calculate();
        if(!modes->currentIndex())network();
    }
    bool tangent_joint(const fr::Node& n)const{
        return n.kind==Joint::Mitre&&!n.corner_arc&&std::ranges::any_of(n.sources,[&](auto i){return view->graph.lines[i].arc.sweep!=0.;});
    }
    QString node_title(int number,const fr::Node& n)const{
        auto label=tangent_joint(n)?tr("Tangent joint"):n.extended?tr("Butt joint"):n.kind==Joint::Free?tr("Endpoint"):
            n.kind==Joint::Mitre?tr("Mitre"):n.kind==Joint::Tee?tr("T joint"):
            n.kind==Joint::Vee?tr("V joint"):n.kind==Joint::Cross?tr("Cross joint"):n.kind==Joint::Radial?tr("Angle bisectors"):tr("Manual trim");
        if(auto ends=elbow_key(n);ends&&std::ranges::find(bends,*ends,&assembly::RouteElbow::ends)!=bends.end())
            label=tr("Elbow EN 10253-1 (3D)");
        if(n.through){
            const auto title=view->graph.lines[*n.through].arc.sweep?tr("Arc %1"):tr("Through line %1");
            label+=" · "+title.arg(position_number(int(*n.through)));
        }
        if(n.extended)label+=" · "+tr("Profile %1").arg(position_number(int(*n.extended)));
        if(n.brace&&!view->members.empty()){
            const auto& member=view->members.at(*n.brace);
            const auto end=&view->graph.nodes.at(member.position.first)==&n?0:1;
            label+=" · "+(member.second_cut[end]?tr("Pointed end"):tr("Butt joint"))+" "+position_number(int(*n.brace));
        }
        return position_number(number)+" · "+label;
    }
    void network(){
        const QSignalBlocker block(tree);
        tree->setCurrentItem(nullptr);tree->clearSelection();
        view->selected=-1;view->active=-1;view->node_mode=false;
        editor_rows->hide();back->hide();rows->clearSelection();
        rows->setVisible(!view->members.empty());
        if(stock.empty())status->setText(tr("Choose a section from Engineering Tables"));
        if(selection_changed)selection_changed();
        view->update();
    }
    void fit_ends(bool all_members){
        if(!neighbours||!view->graph.independent)return;
        const auto targets=neighbours();
        int hits=0;
        bool changed=false;
        for(const auto& m:view->members){
            if(!all_members&&int(m.position.source)!=view->selected)continue;
            const auto offsets=targets.corrections(m);
            auto settings=m.settings;
            for(int end:{0,1})if(offsets[end]){
                ++hits;
                settings.correction_mm[end]=*offsets[end];
            }
            if(settings.correction_mm!=m.settings.correction_mm){
                edits[m.position]=settings;
                changed=true;
            }
        }
        if(changed){
            calculate();
            if(modes->currentIndex()==0&&selection_changed)selection_changed();
        }else refresh();
        status->setText(tr("Ends with a matching face: %1").arg(hits)+" · "+status->text());
    }
    struct StockPreview {
        std::filesystem::file_time_type stamp;
        fr::StockLimits limits;
    };
    std::map<std::string,StockPreview> stock_preview;
    // A draft needs only the relations and nominal axes. Never create Parts,
    // occurrences or new source IDs while scrolling through division modes.
    void preview_division(){
        view->stock_joints.clear();
        if(!division||!division->currentIndex())return;
        std::set<std::string> checked;
        for(int i=0;i<int(view->members.size());++i){
            const auto& m=view->members[i];
            const auto& section=m.settings.section;
            if(m.manual||!paths.contains(section.stock))continue;
            try{
                if(checked.insert(section.stock).second){
                    const auto& file=paths.at(section.stock);
                    const auto stamp=std::filesystem::last_write_time(file);
                    auto it=stock_preview.find(section.stock);
                    if(it==stock_preview.end()||it->second.stamp!=stamp){
                        stock_preview.erase(section.stock);
                        const auto limits=fr::frame_stock_limits(document::PartDocument::load(file),section);
                        stock_preview.emplace(section.stock,StockPreview{stamp,limits});
                    }
                }
                const auto limits=stock_preview.at(section.stock).limits;
                const auto lengths=fr::stock_lengths(m.blank_mm(),limits,workspace::truss::tolerance_mm,division->currentIndex()==1);
                if(lengths.size()==1)continue;
                double s=fr::first_stock_station(m);
                auto& marks=view->stock_joints[i];
                for(std::size_t j=0;j+1<lengths.size();++j)
                    marks.push_back(fr::stock_axis_point(m,s+=lengths[j]));
            }catch(const std::exception&){
                elbow_error=tr("The run cannot be divided within the stock length limits.");
            }
        }
    }
    void calculate(){
        confirmation.clear();show_submission_error({});
        suggestions.clear();accept_pairs->setEnabled(false);
        view->members=solve_members(view->graph);
        preview_elbows();
        preview_division();
        for(int i=0;i<nodes->childCount();++i){
            auto* row=nodes->child(i);
            const auto& n=view->graph.nodes.at(row->data(0,Qt::UserRole).toInt());
            if(n.brace||original.route)row->setText(0,node_title(i,n));
        }
        refresh();
    }
    void refresh(){
        QScopedValueRollback guard(busy,true);
        const auto& members=view->members;
        if(members.empty())return;
        fit_all->setVisible(view->graph.independent&&!members.front().spline);
        fit_one->setVisible(view->graph.independent&&!members.front().spline);
        const bool overview=modes->currentIndex()==0;
        if(overview)rows->setRowCount(int(members.size()));
        view->copies.clear();
        int unique=0,errors=0,extra=0;
        for(int i=0;i<int(members.size());++i){
            const auto& m=members[i];
            const auto pair=pairs.find(m.position);
            const int target=pair==pairs.end()?i:int(pair->second.source);
            const int orientation=orientations.contains(m.position)?orientations.at(m.position):0;
            const bool mismatch=pair!=pairs.end()&&(pairs.contains(pair->second)||!fr::match(members.at(target),m,orientation));
            auto* branch=segments->child(i);
            auto caption=branch->data(0,Qt::UserRole).toString();
            if(target!=i){
                view->copies[i]=target;
                caption+=" · "+tr("Copy of profile %1").arg(position_number(target));
            }
            int joints=0;
            if(auto it=view->stock_joints.find(i);it!=view->stock_joints.end()){
                joints=int(it->second.size());extra+=joints;
                caption+=QString(" · %1×").arg(joints+1);
            }
            const bool clash=view->shortages.contains(i);
            if(clash)caption+="  ·  "+view->shortage(i);
            branch->setText(0,caption);
            const bool inactive=view->graph.inactive.contains(i);
            if(!original.route)branch->setCheckState(0,run_state(i));
            branch->setForeground(0,clash?QBrush(QColor("#e87447")):inactive?QBrush(suppressed_member_color):QBrush{});
            const bool bad=clash||mismatch||m.manual||!paths.contains(m.settings.section.stock);
            if(pair==pairs.end())unique+=1+joints;
            if(bad)++errors;
            if(!overview)continue;
            const auto fmt=[&](double v){return m.manual||clash?QString("—"):QLocale().toString(v,'f',3);};
            auto key=[&](int n){return tr("Profile %1").arg(position_number(n));};
            QString state=m.manual?tr("Manual trim"):mismatch?tr("Mismatch"):
                !suggestions.empty()&&suggestions[i]!=std::size_t(i)?key(int(suggestions[i])):
                target!=i?tr("Copy of profile %1").arg(position_number(target)):QString("—");
            const auto& shown=view->displayed(i);
            if(!original.route){
                activity_cell(rows,i,i);
                if(inactive)state=tr("Suppressed");
            }
            const QStringList cells{position_number(i),stock_name(m.settings),QLocale().toString(m.settings.angle(),'g',8)+"°",
                fmt(view->pipe_length(i)),fmt(shown.reach_mm[0]),fmt(view->tails.contains(i)?view->tails.at(i).back().reach_mm[1]:shown.reach_mm[1]),key(target),state,
                view->graph.lines[i].sketch_normal==fr::Point{}?QString("—"):QLocale().toString(m.settings.height_offset_mm,'f',4)+" mm"};
            for(int j=0;j<cells.size();++j){
                auto* item=new QTableWidgetItem(cells[j]);
                if(inactive)item->setForeground(suppressed_member_color);
                else if(bad)item->setForeground(QColor("#e87447"));
                rows->setItem(i,j,item);
            }
            if(!rows->cellWidget(i,9)){
                auto* open=new QToolButton;
                open->setIcon(resource_icon("open"));
                open->setToolTip(tr("Choose a section from Engineering Tables"));
                open->setAccessibleName(open->toolTip()+" · "+key(i));
                connect(open,&QToolButton::clicked,this,[this,i]{
                    browse_section(profile,i);
                });
                rows->setCellWidget(i,9,open);
            }
        }
        const bool needs_tubes=view->graph.spatial&&(!view->graph.independent||members.front().spline)&&
            std::ranges::any_of(members,[](const auto& m){return !m.settings.section.tube();});
        status->setText(needs_tubes?tr("Use round tubes for connected runs in different planes."):
            !elbow_error.isEmpty()?elbow_error:errors?tr("Positions to review: %1").arg(errors):
            tr("%1 positions · %2 distinct parts").arg(members.size()+extra+view->elbows.size()+view->layers.size()+flange_sets.size()).arg(unique+int(view->elbows.size()+view->layers.size()+flange_sets.size())));
        if(!overview){
            update_editor();
            if(selection_changed)selection_changed();
        }
        view->update();
    }
    // A row addresses a source, never a global display ordinal after filtering.
    std::size_t source_at(int row)const{
        return view->node_mode?view->graph.nodes.at(view->active).sources.at(row):std::size_t(view->selected);
    }
    int end_at(const fr::Member& m)const{
        return m.position.first==std::size_t(view->active)?0:m.position.last==std::size_t(view->active)?1:-1;
    }
    void select_editor_row(int row){
        // The viewport edge can lie outside the stretched RTL header during layout.
        // Select the member by its logical position cell, independently of pixels.
        editor_rows->setCurrentCell(row,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    }
    void focus_row(int row){
        if(!view->node_mode||row<0)return;
        view->selected=int(source_at(row));
        select_editor_row(row);
        view->update();detail->update();
    }
    void edit_offset(int row,int end,double value){
        if(busy)return;
        focus_row(row);
        const auto& m=view->members.at(source_at(row));
        auto s=m.settings;
        s.correction_mm.at(end)=value;
        edits[m.position]=std::move(s);
        calculate();
    }
    void edit_gap(int row,double value){
        if(busy)return;
        focus_row(row);
        auto& n=view->graph.nodes.at(view->active);
        const auto& member=view->members.at(source_at(row));
        const auto side=end_at(member);
        if(n.kind==Joint::Vee){
            // Both branches share the clearance to each other and to the rail.
            n.gap_mm=std::max(0.,value);
            for(auto i:n.sources){
                if(i==n.through)continue;
                const auto& branch=view->members.at(i);
                const int end=end_at(branch);
                if(end<0||!branch.settings.profile_gap_mm[end])continue;
                auto s=branch.settings;s.profile_gap_mm[end]=n.gap_mm;
                edits[branch.position]=s;
            }
        }else if(side>=0&&!member.copes[side].empty()){
            auto s=member.settings;s.profile_gap_mm[side]=std::max(0.,value);edits[member.position]=s;
            if(n.brace==member.position.source)n.brace_gap_mm=*s.profile_gap_mm[side];
            else if(n.extended)n.gap_mm=*s.profile_gap_mm[side];
        }else if(n.kind==Joint::Radial){
            n.gap_mm=value;
        }else if(n.brace==source_at(row)){
            n.brace_gap_mm=value;
        }else if(n.kind==Joint::Mitre&&!n.extended){
            auto distances=fr::mitre_gaps(n,view->members);
            distances.at(row)=value;
            fr::set_mitre_gaps(n,view->members,edits,distances);
        }else{
            // A branch sees the normal clearance after its axial correction.
            // Keep the other branch at a cross fixed when editing this one.
            const auto& m=view->members.at(source_at(row));
            const int end=end_at(m);
            if(end<0||n.extended==m.position.source)return;
            const double scale=std::hypot(1.,m.slope[end]);
            auto s=m.settings;
            if(n.kind!=Joint::Cross)n.gap_mm=std::max(0.,value+s.correction_mm[end]/scale);
            s.correction_mm[end]=(n.gap_mm-value)*scale;
            edits[m.position]=std::move(s);
        }
        calculate();
    }
    void treatment(int row,int choice){
        if(busy||choice<0)return;
        focus_row(row);
        auto& n=view->graph.nodes.at(view->active);
        if(n.corner_arc){
            const auto post=n.sources[n.sources[0]==*n.corner_arc?1:0];
            const auto& m=view->members.at(post);
            const int end=end_at(m);
            if(end<0)return;
            if(n.corner_arc==source_at(row)&&choice==1)choice=2;
            n.set_arc_mitre(choice==2);
            auto s=m.settings;
            if(choice==1)s.profile_gap_mm[end]=n.gap_mm;
            else s.profile_gap_mm[end].reset();
            edits[m.position]=s;
            calculate();
            return;
        }
        if(n.kind==Joint::Tee||n.kind==Joint::Cross||n.kind==Joint::Vee||n.brace==source_at(row)){
            const auto& m=view->members.at(source_at(row));
            const int end=end_at(m);
            if(end<0||m.position.source==n.through)return;
            auto s=m.settings;
            const auto id=std::pair{cached.at(key(view->graph.lines[m.position.source])).occurrence,end};
            if(choice){
                standard_ends.erase(id);
                s.profile_gap_mm[end]=n.brace?n.brace_gap_mm:n.gap_mm;
            }else{
                standard_ends.insert(id);
                s.profile_gap_mm[end].reset();
            }
            edits[m.position]=s;
            calculate();
            return;
        }
        if(!fr::can_extend(view->graph,n))return;
        if(choice==0)n.extended.reset();
        else n.extended=n.sources.at(choice==1?row:1-row);
        if(!original.route){
            const bool cope=choice==3||(choice==1&&box_corner(n)&&
                (rolled(view->members.at(n.sources[0]).settings)||rolled(view->members.at(n.sources[1]).settings)));
            for(int j:{0,1}){
                const auto& m=view->members.at(n.sources[j]);
                const int end=end_at(m);
                if(end<0)continue;
                auto s=m.settings;
                const auto id=std::pair{cached.at(key(view->graph.lines[m.position.source])).occurrence,end};
                const bool shortened=n.extended&&n.extended!=m.position.source;
                if(shortened&&choice==2)standard_ends.insert(id);
                else standard_ends.erase(id);
                if(shortened&&cope)s.profile_gap_mm[end]=n.gap_mm;
                else s.profile_gap_mm[end].reset();
                if(s.profile_gap_mm!=m.settings.profile_gap_mm)edits[m.position]=s;
            }
        }
        calculate();
    }
    QDoubleSpinBox* distance_field(int row,int column,const char* name){
        auto* field=new QDoubleSpinBox;
        field->setObjectName(name);field->setDecimals(4);field->setSuffix(" mm");
        field->setKeyboardTracking(false);field->setRange(-1.e6,1.e6);
        editor_rows->setCellWidget(row,column,field);
        return field;
    }
    void build_editor(){
        editor_rows->setRowCount(0);
        const bool joint=view->node_mode;
        editor_rows->setColumnCount(original.route?9:10);
        QStringList labels{tr("Position"),tr("Section"),tr("Blank [mm]"),tr("Profile rotation")};
        if(joint)labels<<tr("Profile end")<<tr("End cut")<<tr("Weld gap")<<tr("Axial offset");
        else labels<<tr("Correction 1")<<tr("Correction 2")<<tr("Assigned part");
        labels<<tr("Height offset");
        if(!joint)labels<<tr("Copy orientation");
        if(!original.route)labels<<tr("Aktivní");
        editor_rows->setHorizontalHeaderLabels(labels);
        auto* header=editor_rows->horizontalHeader();
        header->setSectionResizeMode(QHeaderView::Stretch);
        if(!original.route){
            header->setMinimumSectionSize(34);
            header->moveSection(header->visualIndex(editor_active_column),1);
            header->setSectionResizeMode(editor_active_column,QHeaderView::ResizeToContents);
        }
        for(int col:{0,2,3,4})if(joint||col!=4){
            header->setSectionResizeMode(col,QHeaderView::Fixed);
            header->resizeSection(col,std::max(col==2?115:col==3?90:76,header->sectionSizeHint(col)+8));
        }
        const int count=joint?int(view->graph.nodes.at(view->active).sources.size()):1;
        editor_rows->setRowCount(count);
        for(int row=0;row<count;++row){
            const auto& m=view->members.at(source_at(row));
            auto* rotation=new QDoubleSpinBox;
            rotation->setRange(-360.,360.);rotation->setSuffix("°");
            rotation->setDecimals(2);rotation->setSingleStep(1.);rotation->setKeyboardTracking(false);
            rotation->setToolTip(tr("Rotate the entire profile at both ends"));
            editor_rows->setCellWidget(row,3,rotation);
            connect(rotation,&QDoubleSpinBox::valueChanged,this,[this,row](double angle){
                if(busy)return;
                focus_row(row);
                const auto& m=view->members.at(source_at(row));
                auto s=m.settings;s.set_angle(angle);edits[m.position]=std::move(s);
                prefer_section_cuts(int(m.position.source));
                calculate();
            });
            if(view->graph.lines[m.position.source].sketch_normal!=fr::Point{}){
                auto* height=distance_field(row,joint?8:7,"frameHeight");
                height->setToolTip(tr("Move the entire profile along the sketch normal"));
                connect(height,&QDoubleSpinBox::valueChanged,this,[this,row,height](double v){
                    if(busy)return;
                    auto& member=view->members.at(source_at(row));
                    if(drag->field==height){
                        // Height is a rigid translation. Reuse the clipped envelope
                        // from the press, independent of the number of mouse events.
                        const auto& base=drag->original;
                        const auto delta=kernel::dimension_scale(view->graph.lines[member.position.source].sketch_normal,
                            v-base.settings.height_offset_mm);
                        member.midpoint=kernel::dimension_add(base.midpoint,delta);
                        for(std::size_t i=0;i<base.outline.size();++i)
                            member.outline[i]=kernel::dimension_add(base.outline[i],delta);
                        member.settings.height_offset_mm=v;
                        edits[member.position]=member.settings;
                        if(selection_changed)selection_changed();
                        return;
                    }
                    focus_row(row);
                    auto s=member.settings;s.height_offset_mm=v;
                    edits[member.position]=std::move(s);
                    calculate();
                });
            }else editor_rows->setItem(row,joint?8:7,new QTableWidgetItem("—"));
            if(!joint){
                for(int end:{0,1}){
                    auto* value=distance_field(row,4+end,end?"frameLast":"frameFirst");
                    connect(value,&QDoubleSpinBox::valueChanged,this,[this,row,end](double v){edit_offset(row,end,v);});
                }
                auto* master=new QComboBox;
                master->setObjectName("frameMaster");
                editor_rows->setCellWidget(row,6,master);
                connect(master,&QComboBox::activated,this,[this,master]{
                    if(busy||master->currentIndex()<0)return;
                    const int target=master->currentData().toInt();
                    const auto key=view->members.at(view->selected).position;
                    if(target==view->selected){pairs.erase(key);orientations.erase(key);}
                    else if(!pairs.contains(key)||pairs.at(key).source!=target){
                        const auto& original=view->members.at(target);
                        const auto fit=fr::match(original,view->members.at(view->selected));
                        if(!fit)return;
                        pairs[key]=original.position;orientations[key]=fit->orientation();
                    }
                    confirmation.clear();suggestions.clear();accept_pairs->setEnabled(false);refresh();
                });
                auto* orientation=new QComboBox;
                orientation->setObjectName("frameCopyOrientation");
                orientation->addItems({tr("Automaticky"),tr("Original orientation"),tr("Swap ends"),
                                       tr("Turn over"),tr("Swap ends and turn over")});
                editor_rows->setCellWidget(row,8,orientation);
                connect(orientation,&QComboBox::activated,this,[this](int index){
                    if(busy||index<0)return;
                    const auto key=view->members.at(view->selected).position;
                    if(!pairs.contains(key))return;
                    const auto& original=view->members.at(pairs.at(key).source);
                    orientations[key]=index?index:fr::match(original,view->members.at(view->selected)).value_or(fr::Match{}).orientation();
                    confirmation.clear();refresh();
                });
                continue;
            }
            const auto& n=view->graph.nodes.at(view->active);
            const int end=end_at(m);
            editor_rows->setItem(row,4,new QTableWidgetItem(end<0?QString("—"):QString::number(end+1)));
            if(n.kind==Joint::Radial){
                editor_rows->setItem(row,5,new QTableWidgetItem(tr("Angle bisectors")));
            }else if(n.brace==m.position.source&&(original.route||m.settings.section.tube())){
                editor_rows->setItem(row,5,new QTableWidgetItem);
            }else if(n.brace==m.position.source||n.corner_arc||
                     ((n.kind==Joint::Tee||n.kind==Joint::Cross||(!original.route&&n.kind==Joint::Vee&&!m.settings.section.tube()))&&
                        n.through!=m.position.source&&end>=0)){
                auto* combo=new QComboBox;
                if(n.corner_arc==m.position.source)combo->addItem(tr("Through profile"));
                else combo->addItems({tr("Standard trim"),tr("Trim by section")});
                if(n.corner_arc)combo->addItem(tr("Mitre"));
                editor_rows->setCellWidget(row,5,combo);
                connect(combo,&QComboBox::currentIndexChanged,this,[this,row](int index){treatment(row,index);});
            }else if(fr::can_extend(view->graph,n)){
                auto* combo=new QComboBox;
                combo->addItems({tr("Mitre"),tr("Extend to outer face"),tr("Trim to profile")});
                if(box_corner(n))combo->addItem(tr("Trim by section"));
                editor_rows->setCellWidget(row,5,combo);
                connect(combo,&QComboBox::currentIndexChanged,this,[this,row](int index){treatment(row,index);});
            }else{
                auto text=end<0||n.through==m.position.source?tr("Through profile"):n.through?tr("Trim to profile"):
                    n.kind==Joint::Free?tr("Endpoint"):n.kind==Joint::Manual?tr("Manual trim"):tangent_joint(n)?tr("Tangent joint"):tr("Mitre");
                editor_rows->setItem(row,5,new QTableWidgetItem(text));
            }
            if(end<0)continue;
            if(n.kind==Joint::Mitre||n.kind==Joint::Radial||n.through){
                auto* gap=distance_field(row,6,row?"frameGapB":"frameGapA");
                if(n.kind==Joint::Radial||n.kind==Joint::Vee)gap->setToolTip(tr("Shared gap between adjacent profiles"));
                connect(gap,&QDoubleSpinBox::valueChanged,this,[this,row](double v){edit_gap(row,v);});
            }
            auto* offset=distance_field(row,7,"frameEndOffset");
            connect(offset,&QDoubleSpinBox::valueChanged,this,[this,row,end](double v){edit_offset(row,end,v);});
        }
    }
    QPushButton* add_set{};
    QWidget* set_editor{};
    QComboBox *set_list{},*set_from{},*set_drill{};
    QDoubleSpinBox *set_station{},*set_thickness{},*set_roll{},*set_near{},*set_far{};
    std::string set_id;
    auto current_set(){
        return std::ranges::find_if(flange_sets,[&](const auto& s){return s.occurrences[1]==set_id;});
    }
    void update_sets(){
        if(view->node_mode||view->selected<0)return;
        QScopedValueRollback guard(busy,true);
        const auto& m=view->members.at(view->selected);
        const auto& run=cached.at(key(view->graph.lines[m.position.source]));
        add_set->setVisible(!m.spline&&!m.bend_radius_mm&&m.settings.section.tube()&&!m.manual);
        update_stations(!add_set->isHidden());
        set_list->clear();
        for(const auto& s:flange_sets)if(s.run==run.occurrence){
            set_list->addItem(tr("Set %1").arg(set_list->count()+1),QString::fromStdString(s.occurrences[1]));
        }
        set_editor->setVisible(set_list->count()>0);
        if(!set_list->count())return;
        set_list->setCurrentIndex(std::max(0,set_list->findData(QString::fromStdString(set_id))));
        set_id=set_list->currentData().toString().toStdString();
        const auto& s=*current_set();
        set_from->setCurrentIndex(s.endpoint==run.first_point?0:1);
        set_station->setValue(s.station_mm);set_thickness->setValue(s.installed_mm);
        set_roll->setValue(s.roll_degrees);set_near->setValue(s.insertion_mm[0]);set_far->setValue(s.insertion_mm[1]);
        // Keep a saved mismatch visible for repair when the tube diameter changes.
        set_drill->clear();
        set_drill->addItem(tr("Automatic"),0);
        for(int n:fr::drilling_options){
            if(n==s.drilling||(flange_sizes&&std::ranges::any_of(*flange_sizes,[&](const auto& f){
                return f.holes==n&&std::abs(f.pipe-m.settings.section.width_mm)<=workspace::truss::tolerance_mm;
            })))set_drill->addItem(tr("%1 holes").arg(n),n);
        }
        set_drill->setCurrentIndex(set_drill->findData(s.drilling));
    }
    void setup_sets(QVBoxLayout* controls){
        add_set=new QPushButton(tr("Insert flange set"));
        add_set->setObjectName("routeAddSet");controls->addWidget(add_set);
        set_editor=new QWidget;controls->addWidget(set_editor);
        auto* grid=new QGridLayout(set_editor);
        grid->setContentsMargins(0,0,0,0);
        set_list=new QComboBox;grid->addWidget(set_list,0,0);
        auto* remove=new QPushButton(tr("Remove set"));grid->addWidget(remove,0,1);
        remove->setObjectName("routeRemoveSet");
        set_from=new QComboBox;set_from->setObjectName("routeSetEnd");
        set_from->addItems({tr("From start"),tr("From end")});grid->addWidget(set_from,1,0);
        set_drill=new QComboBox;set_drill->setObjectName("routeSetDrilling");
        grid->addWidget(set_drill,6,1);grid->addWidget(new QLabel(tr("Drilling")),6,0);
        const auto field=[&](int row,const char* name,const QString& title,double low=0.,bool degrees=false){
            auto* input=new QDoubleSpinBox;input->setObjectName(name);
            input->setDecimals(4);input->setRange(low,degrees?360.:1.e6);
            input->setKeyboardTracking(false);input->setSuffix(degrees?"°":" mm");
            if(!title.isEmpty())grid->addWidget(new QLabel(title),row,0);
            grid->addWidget(input,row,1);
            return input;
        };
        set_station=field(1,"routeSetStation",{});
        set_station->setToolTip(tr("Distance to the middle of the gasket."));
        set_thickness=field(2,"routeGasket",tr("Gasket (installed)"),.0001);
        set_roll=field(3,"routeSetRoll",tr("Bolt circle angle"),-360.,true);
        set_near=field(4,"routeSetNear",tr("Near insertion"));
        set_far=field(5,"routeSetFar",tr("Far insertion"));
        connect(add_set,&QPushButton::clicked,this,[this]{
            const auto& m=view->members.at(view->selected);
            const auto& run=cached.at(key(view->graph.lines[m.position.source]));
            auto& s=flange_sets.emplace_back();
            s.run=run.occurrence;s.endpoint=run.first_point;s.station_mm=m.endpoint_reach_mm;
            for(auto& id:s.occurrences)id=kernel::make_stable_id();
            set_id=s.occurrences[1];
            calculate();
        });
        connect(remove,&QPushButton::clicked,this,[this]{
            if(auto it=current_set();it!=flange_sets.end()){flange_sets.erase(it);calculate();}
        });
        connect(set_list,&QComboBox::currentIndexChanged,this,[this]{
            if(busy)return;
            set_id=set_list->currentData().toString().toStdString();update_sets();
        });
        const auto edit=[this]{
            if(busy||view->selected<0)return;
            auto it=current_set();
            if(it==flange_sets.end())return;
            const auto& run=cached.at(key(view->graph.lines[view->members.at(view->selected).position.source]));
            if(it->run!=run.occurrence)return;
            it->endpoint=set_from->currentIndex()?run.last_point:run.first_point;
            it->station_mm=set_station->value();it->installed_mm=set_thickness->value();
            it->roll_degrees=set_roll->value();it->drilling=set_drill->currentData().toInt();
            it->insertion_mm={set_near->value(),set_far->value()};
            calculate();
        };
        for(auto* box:{set_station,set_thickness,set_roll,set_near,set_far})
            connect(box,&QDoubleSpinBox::valueChanged,this,edit);
        for(auto* combo:{set_from,set_drill})connect(combo,&QComboBox::currentIndexChanged,this,edit);
    }
    void update_editor(){
        if(original.route)update_sets();
        const auto* node=view->node_mode?&view->graph.nodes.at(view->active):nullptr;
        if(elbow){
            const QSignalBlocker block(elbow);
            const auto ends=node?elbow_key(*node):std::nullopt;
            elbow->setVisible(ends.has_value());
            elbow->setChecked(ends&&std::ranges::find(bends,*ends,&assembly::RouteElbow::ends)!=bends.end());
        }
        if(node){
            const auto title=node_title(nodes->indexOfChild(tree->currentItem()),*node);
            tree->currentItem()->setText(0,title);
            selection_title->setText(tr("Joint")+" "+title);
        }
        for(int row=0;row<editor_rows->rowCount();++row){
            const int i=int(source_at(row));
            const auto& m=view->members.at(i);
            const auto& s=m.settings;
            const auto label=tr("Profile %1").arg(position_number(i));
            if(!original.route)activity_cell(editor_rows,row,i);
            editor_rows->setItem(row,0,new QTableWidgetItem(position_number(i)));
            editor_rows->setItem(row,1,new QTableWidgetItem(stock_name(s)));
            editor_rows->setItem(row,2,new QTableWidgetItem(m.manual||view->shortages.contains(i)?QString("—"):QLocale().toString(view->pipe_length(i),'f',3)));
            auto combo=[&](int col){return qobject_cast<QComboBox*>(editor_rows->cellWidget(row,col));};
            auto distance=[&](int col){return qobject_cast<QDoubleSpinBox*>(editor_rows->cellWidget(row,col));};
            distance(3)->setValue(s.angle());
            if(auto* height=distance(node?8:7))height->setValue(s.height_offset_mm);
            if(!node){
                selection_title->setText(label);
                variants(profile,stock_name(s));
                for(int end:{0,1}){
                    const bool fixed=view->elbow_at.contains(end?m.position.last:m.position.first);
                    distance(4+end)->setEnabled(!fixed&&!m.spline);
                    distance(4+end)->setValue(fixed?0.:s.correction_mm[end]);
                }
                auto* master=combo(6);
                master->clear();master->addItem(tr("Independent"),i);
                for(int j=0;j<i;++j){
                    const auto& other=view->members[j];
                    const bool assigned=pairs.contains(m.position)&&pairs.at(m.position)==other.position;
                    if(!assigned&&(pairs.contains(other.position)||!fr::match(other,m)))continue;
                    master->addItem(tr("Copy of profile %1").arg(position_number(j)),j);
                    if(auto it=pairs.find(m.position);it!=pairs.end()&&it->second==other.position)
                        master->setCurrentIndex(master->count()-1);
                }
                master->setEnabled(!std::ranges::any_of(pairs,[&](const auto& pair){return pair.second==m.position;}));
                combo(8)->setEnabled(pairs.contains(m.position));
                combo(8)->setCurrentIndex(!pairs.contains(m.position)?-1:orientations.contains(m.position)?orientations.at(m.position):0);
                if(pairs.contains(m.position)){
                    const auto target=int(pairs.at(m.position).source);
                    selection_title->setText(label+" · "+tr("Copy of profile %1").arg(position_number(target)));
                }
                continue;
            }
            const int end=end_at(m);
            if(end<0)continue;
            if(node->brace==m.position.source&&!combo(5))
                editor_rows->item(row,5)->setText(m.second_cut[end]?tr("Pointed end"):tr("Butt joint"));
            if(node->corner_arc){
                const auto& post=view->members.at(node->sources[node->sources[0]==*node->corner_arc?1:0]);
                if(node->corner_arc==m.position.source)combo(5)->setCurrentIndex(int(node->kind==Joint::Mitre));
                else combo(5)->setCurrentIndex(node->kind==Joint::Mitre?2:int(bool(post.settings.profile_gap_mm[end_at(post)])));
            }else if(auto* cut=combo(5))cut->setCurrentIndex(node->through||node->brace==m.position.source?int(bool(s.profile_gap_mm[end])):
                !node->extended?0:*node->extended==m.position.source?1:s.profile_gap_mm[end]?3:2);
            const bool fixed=elbow&&elbow->isChecked();
            if(auto* cut=combo(5)){
                cut->setEnabled(!fixed);
                if(fixed){
                    cut->setPlaceholderText(tr("Elbow EN 10253-1 (3D)"));
                    cut->setCurrentIndex(-1);
                }
            }else if(elbow&&elbow_key(*node)){
                editor_rows->item(row,5)->setText(fixed?tr("Elbow EN 10253-1 (3D)"):tr("Mitre"));
            }
            distance(7)->setEnabled(!fixed);
            distance(7)->setValue(fixed?0.:s.correction_mm[end]);
            if(auto* gap=distance(6)){
                const bool adjustable=!fixed&&node->extended!=m.position.source&&node->through!=m.position.source;
                gap->setEnabled(adjustable);
                gap->setSpecialValueText(adjustable?QString{}:QString("—"));
                gap->setSuffix(adjustable?" mm":"");
                const double value=!adjustable?0.:!m.copes[end].empty()?m.copes[end].front().gap:
                    (node->kind==Joint::Radial||node->kind==Joint::Vee)?node->gap_mm:
                    node->brace==m.position.source?node->brace_gap_mm:
                    node->kind==Joint::Mitre&&!node->extended?
                    fr::mitre_gaps(*node,view->members).at(row):node->gap_mm-s.correction_mm[end]/std::hypot(1.,m.slope[end]);
                gap->setRange(std::min(0.,value),std::max(1.e6,value));
                gap->setValue(value);
            }
        }
        detail->update();
    }
    void inspect(QTreeWidgetItem* item){
        if(busy||!item||!item->parent())return;
        if(!modes->isTabEnabled(1)){
            if(item->parent()!=segments)return;
            const QSignalBlocker block(tree);
            tree->setCurrentItem(item);
            view->selected=segments->indexOfChild(item);
            last_pick.clear();
            if(selection_changed)selection_changed();
            view->update();
            return;
        }
        QScopedValueRollback guard(busy,true);
        const QSignalBlocker block(tree);
        item->parent()->setExpanded(true);
        tree->setCurrentItem(item);tree->scrollToItem(item);
        view->node_mode=item->parent()==nodes;
        view->active=view->node_mode?item->data(0,Qt::UserRole).toInt():-1;
        view->selected=view->node_mode?int(source_at(0)):segments->indexOfChild(item);
        rows->hide();back->show();modes->setCurrentIndex(1);
        section_tools->setVisible(!view->node_mode);
        build_editor();
        update_editor();
        editor_rows->show();select_editor_row(0);
        finish_input();
        view->update();
    }
public:
    std::function<fr::NeighbourPlanes()> neighbours;
    std::function<void()> selection_changed;
    void finish_input(){
        active=-1;last_pick.clear();
        refresh_input();
    }
    const std::string* offer(const viewer::ViewerCandidate& c)const{
        if(!isEnabled()||active<0||c.geometry!=viewer::CandidateGeometry::Display)return nullptr;
        const auto it=pick_ids.find({c.instance_path,c.owner_id});
        if(it==pick_ids.end())return nullptr;
        if(c.kind==viewer::CandidateKind::Edge||c.semantic_key.starts_with("curve:from:")){
            const auto& lines=inputs.at(it->second).lines;
            if(!std::ranges::any_of(lines,[&](const auto& l){return l.source.segment==c.semantic_key||
                (l.spline&&std::ranges::find(l.spline->segment_keys,c.semantic_key)!=l.spline->segment_keys.end());}))return nullptr;
        }else if(c.kind!=viewer::CandidateKind::SketchSegment&&c.kind!=viewer::CandidateKind::SketchCurve)return nullptr;
        return &it->second;
    }
    void pick(const viewer::ViewerCandidate& c){
        if(const auto* id=offer(c))pick_source(*id);
    }
    void pick_tree(QTreeWidgetItem* item){
        if(!item||!isEnabled()||active<0)return;
        const auto role=item->data(0,Qt::UserRole+3).toString();
        if(role=="assembly-sketch-container"||role=="assembly-cut"||role=="part-container"){
            // A feature row owns the container ID. Only its direct Sketch child
            // has the native ID used by the View and the frame definition.
            const auto child_role=role=="part-container"?"part-sketch":"assembly-sketch";
            QTreeWidgetItem* sketch=nullptr;
            for(int i=0;i<item->childCount();++i){
                auto* child=item->child(i);
                if(child->data(0,Qt::UserRole+3).toString()!=child_role)continue;
                if(sketch)return;
                sketch=child;
            }
            if(!sketch)return;
            item=sketch;
        }else if(role!="assembly-sketch"&&role!="part-sketch"&&
            !(original.route&&role=="assembly-construction"))return;
        std::string path;
        for(auto* row=item;row&&path.empty();row=row->parent())
            path=row->data(0,Qt::UserRole+1).toString().toStdString();
        const auto key=item->data(0,Qt::UserRole).toString().toStdString();
        if(role=="assembly-construction"){
            const auto it=inputs.find(key);
            if(it!=inputs.end()&&it->second.occurrence==path)pick_source(it->first);
        }else if(const auto it=pick_ids.find({path,key});it!=pick_ids.end())pick_source(it->second);
    }
    void pick_source(const std::string& id){
        if(std::ranges::find(selected,id)!=selected.end())return;
        if(active==int(selected.size()))selected.push_back(id);
        else{inspected.erase(selected[active]);selected[active]=id;}
        last_pick=id;
        active=int(selected.size());
        rebuild();
    }
    std::optional<viewer::ExtentManipulator> height_handle()const{
        if(active>=0||view->selected<0||view->selected>=int(view->members.size()))return {};
        const auto& m=view->members[view->selected];
        const auto normal=view->graph.lines[m.position.source].sketch_normal;
        if(normal==fr::Point{}||m.outline.empty())return {};
        return viewer::ExtentManipulator{"frame_height",{},m.midpoint,normal,0.,true};
    }
    void connect_height_drag(viewer::MeshView* scene){
        scene->set_extent_manipulator_callbacks(
            [this,scene](const std::string&){
                if(!height_handle())return;
                const int row=view->node_mode?editor_rows->currentRow():0;
                if(row<0||source_at(row)!=std::size_t(view->selected))return;
                auto* field=qobject_cast<QDoubleSpinBox*>(editor_rows->cellWidget(row,view->node_mode?8:7));
                drag->begin(*scene,field,view->members[view->selected]);
            },
            [this,scene](const std::string&,double){drag->move(*scene);},
            [this]{
                const bool changed=drag->field&&drag->field->value()!=drag->original.settings.height_offset_mm;
                drag->end();
                if(changed)calculate();
            });
    }
    // Draw the same clipped outside envelope as the solver, including both
    // cut ends. This also works for a new member with no generated Part yet.
    static void tube_wire(std::vector<kernel::ViewerEdge>& edges,const fr::Member& m,const auto& stroke){
        using namespace kernel;
        const auto& s=m.settings;
        const double r=.5*s.section.width_mm;
        if(m.spline){
            const auto& stations=m.spline->display;
            const auto point=[&](const auto& p,int i){
                const auto angle=std::numbers::pi*(i%64)/32.;
                const auto v=dimension_cross(p.tangent,p.normal);
                return dimension_add(p.point,dimension_add(dimension_scale(p.normal,r*std::cos(angle)),dimension_scale(v,r*std::sin(angle))));
            };
            for(const auto* end:{&stations.front(),&stations.back()}){
                stroke(point(*end,0),point(*end,1));
                for(int i=2;i<=64;++i)edges.back().points.push_back(point(*end,i));
            }
            for(int i:{0,16,32,48}){
                stroke(point(stations[0],i),point(stations[1],i));
                for(std::size_t j=2;j<stations.size();++j)edges.back().points.push_back(point(stations[j],i));
            }
            return;
        }
        const auto normal=dimension_cross(m.tangent,m.transverse);
        const auto rim=[&](double fraction,int i){
            const double angle=std::numbers::pi*(i%64)/32.;
            double across=r*std::cos(angle),depth=r*std::sin(angle);
            double axial=std::lerp(-m.rim_reach(0,across,depth),m.rim_reach(1,across,depth),fraction);
            if(const auto radius=m.bend_radius_mm){
                const double rho=radius-across,theta=axial/radius;
                across=radius-rho*std::cos(theta);
                axial=rho*std::sin(theta);
            }
            const auto offset=dimension_add(dimension_scale(m.transverse,across),dimension_scale(normal,depth));
            return dimension_add(dimension_add(m.midpoint,offset),dimension_scale(m.tangent,axial));
        };
        for(int end:{0,1}){
            stroke(rim(end,0),rim(end,1));
            for(int i=2;i<=64;++i)edges.back().points.push_back(rim(end,i));
        }
        for(int i:{0,16,32,48}){
            stroke(rim(0,i),rim(1,i));
            if(m.bend_radius_mm){
                auto& wire=edges.back().points;wire.clear();
                const auto n=m.outline.size()/2;
                for(std::size_t j=0;j<n;++j)wire.push_back(rim(double(j)/(n-1),i));
            }
        }
    }
    static void layer_wire(std::vector<kernel::ViewerEdge>& edges,const fr::FlangeLayer& layer){
        using namespace kernel::sheet_material;
        const auto& site=layer.position;
        const auto& f=layer.size;
        const auto z=unit(sub(site.last,site.first)),x=layer.clock,y=cross(z,x);
        const auto radial=[&](double angle,double r){return add(mul(x,r*std::cos(angle)),mul(y,r*std::sin(angle)));};
        const auto wire=[&]()->auto&{
            auto& e=edges.emplace_back();e.reference.owner_id=site.occurrence;
            e.reference.semantic_key="frame:preview:"+std::to_string(edges.size());
            return e.points;
        };
        const auto cylinder=[&](fr::Point a,fr::Point b,double diameter,int count){
            for(auto center:{a,b}){
                auto& ring=wire();
                for(int i=0;i<=count;++i)ring.push_back(add(center,radial(2.*std::numbers::pi*(i%count)/count,.5*diameter)));
            }
            for(int i=0;i<4;++i){
                const auto v=radial(.5*std::numbers::pi*i,.5*diameter);
                wire()={add(a,v),add(b,v)};
            }
        };
        cylinder(site.first,site.last,f.bore,48);
        const auto plate=sub(site.last,mul(z,f.raised));
        cylinder(site.first,plate,f.outside,64);
        if(!f.holes)return;
        cylinder(plate,site.last,f.face,64);
        for(int i=0;i<f.holes;++i){
            const auto offset=radial(2.*std::numbers::pi*i/f.holes,.5*f.pitch);
            cylinder(add(site.first,offset),add(plate,offset),f.hole,24);
        }
    }
    void append_wire(std::vector<kernel::ViewerEdge>& edges,std::size_t row)const{
        using namespace kernel;
        if(view->shortages.contains(row))return;
        const auto& line=view->graph.lines[row];
        const auto& occurrence=cached.at(key(line)).occurrence;
        auto stroke=[&](Vec3 a,Vec3 b){
            auto& e=edges.emplace_back();
            e.reference.owner_id=occurrence;
            e.reference.semantic_key="frame:preview:"+std::to_string(edges.size());
            e.points={a,b};
        };
        if(view->members.empty()||view->members[row].outline.empty()){
            stroke(line.a,line.b);edges.back().points=preview_axis(line);return;
        }
        const auto& site=view->displayed(row);
        const auto paired=pairs.find(site.position);
        const auto& m=paired==pairs.end()?site:view->members.at(paired->second.source);
        if(m.outline.empty()){stroke(line.a,line.b);edges.back().points=preview_axis(line);return;}
        const auto start=edges.size();
        // Keep the design in the plan. The 3D overlay shows the actual
        // assigned Part in its own orientation, including a deliberate mismatch.
        const auto map_copy=qScopeGuard([&]{
            if(paired==pairs.end())return;
            const auto fit=orientations.contains(site.position)?fr::Match::from_orientation(orientations.at(site.position)):
                fr::match(m,site).value_or(fr::Match{});
            const double a=fit.reverse_ends?-1.:1.,b=fit.reverse_width?-1.:1.;
            const auto local=dimension_cross(m.tangent,m.transverse);
            const auto depth=dimension_cross(site.tangent,site.transverse);
            const auto offset=[](const auto& member){return member.bend_radius_mm?0.:
                (member.reach_mm[1]-member.reach_mm[0])*.5;};
            const double shift=offset(site)-a*offset(m);
            for(auto i=start;i<edges.size();++i)for(auto& point:edges[i].points){
                const auto d=dimension_sub(point,m.midpoint);
                point=dimension_add(site.midpoint,dimension_add(dimension_scale(site.tangent,shift+a*dimension_dot(m.tangent,d)),
                    dimension_add(dimension_scale(site.transverse,b*dimension_dot(m.transverse,d)),dimension_scale(depth,a*b*dimension_dot(local,d)))));
            }
        });
        const auto& s=m.settings;
        const auto half=dimension_scale(dimension_cross(m.tangent,m.transverse),.5*s.depth());
        if(s.section.tube()){
            tube_wire(edges,m,stroke);
            if(view->tails.contains(row))for(const auto& piece:view->tails.at(row))tube_wire(edges,piece,stroke);
            for(const auto& layer:view->layers)if(layer.run==row)layer_wire(edges,layer);
            return;
        }
        if(s.roll_degrees||m.has_copes()){
            // Parametric rails of the rolled box, clipped in section coordinates.
            const auto normal=dimension_cross(m.tangent,m.transverse);
            auto corner=[&](int i){
                const auto x=(i==0||i==3?-.5:.5)*s.section.height_mm;
                const auto y=(i<2?-.5:.5)*s.section.width_mm;
                return std::pair{x*s.sine()+y*s.cosine(),y*s.sine()-x*s.cosine()};
            };
            auto point=[&](double v,double d,double r){
                if(m.bend_radius_mm){
                    const double rho=m.bend_radius_mm-v,theta=r/m.bend_radius_mm;
                    v=m.bend_radius_mm-rho*std::cos(theta);
                    r=rho*std::sin(theta);
                }
                return dimension_add(m.midpoint,dimension_add(dimension_scale(normal,d),
                    dimension_add(dimension_scale(m.tangent,r),dimension_scale(m.transverse,v))));
            };
            for(int i=0;i<4;++i){
                const auto [v,d]=corner(i);
                const auto [w,z]=corner((i+1)%4);
                const auto a=-m.rim_reach(0,v,d),b=m.rim_reach(1,v,d);
                stroke(point(v,d,a),point(v,d,b));
                if(m.bend_radius_mm){
                    const auto n=m.outline.size()/2;
                    auto& wire=edges.back().points;wire.clear();
                    for(std::size_t j=0;j<n;++j)wire.push_back(point(v,d,std::lerp(a,b,double(j)/(n-1))));
                }
                for(int end:{0,1}){
                    const auto at=[&](double fraction){
                        const auto y=std::lerp(v,w,fraction),depth=std::lerp(d,z,fraction);
                        return point(y,depth,(end?1.:-1.)*m.rim_reach(end,y,depth));
                    };
                    stroke(at(0.),at(1.));
                    if(m.circular_cut[end]||!m.copes[end].empty()){
                        auto& wire=edges.back().points;wire.clear();
                        for(int j=0;j<=32;++j)wire.push_back(at(j/32.));
                    }else if(const auto& plane=m.second_cut[end];plane&&v!=w){
                        const auto y=(plane->reach-m.reach_mm[end])/(m.slope[end]-plane->slope);
                        const auto fraction=(y-v)/(w-v);
                        if(fraction>0.&&fraction<1.){
                            auto& wire=edges.back().points;
                            wire.insert(wire.begin()+1,at(fraction));
                        }
                    }
                }
            }
            return;
        }
        if(m.bend_radius_mm){
            // Two curved edges and two radial ends per face. The intermediate
            // display samples are not separate profiles or transverse ribs.
            const auto count=m.outline.size()/2;
            for(const auto offset:{half,dimension_scale(half,-1.)}){
                for(auto start:{std::size_t(0),count}){
                    stroke({},{});
                    auto& points=edges.back().points;
                    points.clear();points.reserve(count);
                    for(std::size_t i=start;i<start+count;++i)points.push_back(dimension_add(m.outline[i],offset));
                }
                stroke(dimension_add(m.outline.front(),offset),dimension_add(m.outline.back(),offset));
                stroke(dimension_add(m.outline[count-1],offset),dimension_add(m.outline[count],offset));
            }
            for(const auto i:{std::size_t(0),count-1,count,2*count-1})
                stroke(dimension_sub(m.outline[i],half),dimension_add(m.outline[i],half));
            return;
        }
        if(m.circular_cut[0]||m.circular_cut[1]){
            // Join samples along each cap. Only the four actual corners
            // receive transverse strokes in the wire preview.
            const auto across=[&](auto p){return dimension_dot(dimension_sub(p,m.midpoint),m.transverse);};
            std::size_t split=1;
            while(split<m.outline.size()&&across(m.outline[split])>across(m.outline[split-1])+1.e-9)++split;
            if(split<m.outline.size()){
                for(const auto offset:{half,dimension_scale(half,-1.)}){
                    for(auto start:{std::size_t(0),split}){
                        stroke({},{});
                        auto& points=edges.back().points;
                        points.clear();
                        const auto stop=start?m.outline.size():split;
                        for(auto i=start;i<stop;++i)points.push_back(dimension_add(m.outline[i],offset));
                        stroke(dimension_add(m.outline[stop-1],offset),dimension_add(m.outline[stop%m.outline.size()],offset));
                    }
                }
                for(auto i:{std::size_t(0),split-1,split,m.outline.size()-1})
                    stroke(dimension_sub(m.outline[i],half),dimension_add(m.outline[i],half));
                return;
            }
        }
        auto prev=m.outline.back();
        for(const auto& p:m.outline){
            stroke(dimension_sub(prev,half),dimension_sub(p,half));
            stroke(dimension_add(prev,half),dimension_add(p,half));
            stroke(dimension_sub(p,half),dimension_add(p,half));
            prev=p;
        }
    }
    std::vector<kernel::ViewerEdge> selected_wire()const{
        std::vector<kernel::ViewerEdge> edges;
        if(const auto* node=view->selected_node()){
            edges.reserve(12*node->sources.size());
            for(auto i:node->sources)append_wire(edges,i);
        }else if(view->selected>=0&&view->selected<int(view->graph.lines.size()))
            append_wire(edges,std::size_t(view->selected));
        else if(modes->currentIndex()==0){
            edges.reserve(12*view->members.size());
            for(std::size_t i=0;i<view->members.size();++i)if(!view->graph.inactive.contains(i))append_wire(edges,i);
        }
        for(const auto& [id,m]:view->elbows){
            if(const auto* node=view->selected_node()){
                const auto where=view->elbow_at.find(view->active);
                if(where==view->elbow_at.end()||where->second!=id)continue;
            }else if(view->selected>=0||modes->currentIndex()!=0)continue;
            tube_wire(edges,m,[&](kernel::Vec3 a,kernel::Vec3 b){
                auto& e=edges.emplace_back();
                e.reference.owner_id=id;
                e.reference.semantic_key="frame:preview:"+std::to_string(edges.size());
                e.points={a,b};
            });
        }
        return edges;
    }
    std::set<viewer::EdgeKey> highlights()const{
        std::set<viewer::EdgeKey> keys;
        for(const auto& id:selected)if(inspected.contains(id)||id==last_pick){
            const auto& sk=inputs.at(id);
            for(const auto& line:sk.lines){
                if(line.spline){
                    for(const auto& id:line.spline->segment_keys)keys.insert({sk.sketch,id,sk.occurrence});
                    continue;
                }
                if(line.source.segment.starts_with("curve:")&&!line.source.segment.starts_with("curve:from:")){
                    keys.insert({sk.sketch,line.source.segment,sk.occurrence});
                    continue;
                }
                if(line.source.segment.starts_with("curve:from:")){
                    for(const auto& key:{line.source.segment,line.first_point,line.second_point})
                        keys.insert({sk.sketch,key,sk.occurrence});
                    continue;
                }
                keys.insert({sk.sketch,(line.arc.sweep?"arc:":"segment:")+line.source.segment,sk.occurrence});
                keys.insert({sk.sketch,"point:"+line.first_point,sk.occurrence});
                keys.insert({sk.sketch,"point:"+line.second_point,sk.occurrence});
            }
        }
        return keys;
    }
    FrameDialog(QWidget* parent,const ApplicationSettings& config,
            std::function<FileManagerNativeParameters(const QString&)> metadata,std::vector<fr::SketchSource> sources,
            const std::string& prefix,
            assembly::FrameDefinition saved,Commit callback,const assembly::AssemblyDocument& doc,
            std::function<fr::StationPorts(const std::string&)> resolve_station={})
        :PropertiesSubWindow(saved.route?tr("Route"):tr("Frame structure"),parent),Draft(fr::route_input(std::move(saved))),settings(config),parameters(std::move(metadata)),commit(std::move(callback)){
        read_ports=std::move(resolve_station);
        if(!original.route){
            const auto saved_frame=std::ranges::find(doc.frames,original.id,&assembly::FrameDefinition::id);
            if(saved_frame!=doc.frames.end())activity=initial_activity=fr::frame_activity(doc,*saved_frame);
        }
        for(auto& sk:sources){
            sk.occurrence=prefix+sk.occurrence;
            pick_ids.emplace(SourceKey{sk.occurrence,sk.sketch},sk.id);
            inputs.emplace(sk.id,std::move(sk));
        }
        active=selected.empty()?0:-1;
        setObjectName(original.route?"routeLayoutDialog":"frameLayoutDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);
        load_sections(settings.file_manager,paths,&stock);
        profile->setPlaceholderText(tr("Choose profile…"));
        auto* body=content_layout();
        auto* note=new QLabel(original.route?tr("Select sketches and 3D curves. OK creates stock pieces in the assembly folder."):tr("OK creates the parts in the assembly folder. Parts from deselected sketches remain independent components."));
        note->setWordWrap(true);body->addWidget(note);
        references->setObjectName("frameSketchReferences");
        references->setHorizontalHeaderLabels({"#",{},original.route?tr("Sketches and 3D curves"):tr("Sketches"),{}});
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
        mixed->setText(original.route?tr("Use round tubes for connected runs in different planes."):tr("This frame combines assembly and skeleton sketches. Only connected members need a common plane."));
        body->addWidget(mixed);
        auto* top=new QHBoxLayout;
        tree->setObjectName("frameSources");tree->setHeaderHidden(true);tree->setMinimumWidth(320);
        tree->setMaximumWidth(340);tree->setMinimumHeight(190);tree->setUniformRowHeights(true);
        segments->setText(0,tr("Members"));nodes->setText(0,tr("Nodes"));
        top->addWidget(tree);top->addWidget(view,1);
        body->addLayout(top,2);
        auto* solver=new QWidget;
        auto* editor=new QHBoxLayout(solver);
        editor->addWidget(detail,2);
        auto* tools_panel=new QVBoxLayout;
        tools_panel->addWidget(selection_title);
        section_name->setText(tr("Choose a section from Engineering Tables"));
        auto* chooser=new QVBoxLayout(section_tools);
        chooser->setContentsMargins(0,0,0,0);
        chooser->addWidget(section_name);
        profile->setObjectName("frameSection");profile->setMinimumContentsLength(14);
        profile->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        auto browse=[this](QComboBox* target,const char* name){
            auto* open=new QToolButton;
            open->setObjectName(name);open->setIcon(resource_icon("open"));
            open->setToolTip(tr("Choose a section from Engineering Tables"));
            open->setEnabled(!paths.empty());
            connect(open,&QToolButton::clicked,this,[this,target]{browse_section(target);});
            return open;
        };
        auto* single=new QHBoxLayout;
        single->addWidget(profile,1);single->addWidget(browse(profile,"frameBrowseSection"));
        chooser->addLayout(single);
        fit_one->setObjectName("frameFitOne");
        fit_all->setObjectName("frameFitAll");
        for(auto* button:{fit_all,fit_one}){
            button->setToolTip(tr("Copy distances to perpendicular faces of other frames at both ends. Run again after moving the frames."));
            connect(button,&QPushButton::clicked,this,[this,button]{fit_ends(button==fit_all);});
        }
        chooser->addWidget(fit_one);
        tools_panel->addWidget(section_tools);
        if(original.route){
            bends=original.route->elbows;
            flange_sets=original.route->flange_sets;
            stations=original.route->stations;
            setup_stations(chooser);
            setup_sets(chooser);
            elbow=new QCheckBox(tr("Elbow EN 10253-1 (3D)"));
            elbow->setObjectName("routeElbow");
            elbow->setToolTip(tr("Fit a catalogue elbow between two straight tubes of the same size. The angle follows the node."));
            tools_panel->addWidget(elbow);
            connect(elbow,&QCheckBox::toggled,this,[this](bool on){
                const auto* node=view->selected_node();
                if(!node||busy)return;
                const auto ends=elbow_key(*node);
                if(!ends)return;
                std::erase_if(bends,[&](const auto& e){return e.ends==*ends;});
                if(on){
                    const auto& saved=original.route->elbows;
                    const auto old=std::ranges::find(saved,*ends,&assembly::RouteElbow::ends);
                    bends.push_back({*ends,old==saved.end()?kernel::make_stable_id():old->occurrence});
                    std::ranges::sort(bends,{},&assembly::RouteElbow::ends);
                }
                calculate();
            });
        }
        tools_panel->addStretch();
        editor->addLayout(tools_panel,1);
        modes->setObjectName("frameModes");
        auto* help=new QLabel(original.route?tr("Straight runs use MIN_LENGTH and MAX_LENGTH from the profile unless overridden here. Curved members stay in one piece."):tr("Division uses the maximum length from each profile’s Relations. Circular arcs are measured along the profile axis. Posts are trimmed to the curved profile."));
        help->setWordWrap(true);
        auto* hint=new QLabel(tr("Click a member, profile number or joint to edit it. Drag the purple point in the 3D view to adjust the height."));
        hint->setWordWrap(true);
        auto* overview=new QWidget;
        auto* global=new QVBoxLayout(overview);
        global->addWidget(help);
        global->addWidget(hint);
        if(original.route){
            auto* limits=new QHBoxLayout;
            auto add_limit=[&](const QString& label,const char* name,double minimum,std::optional<double> initial){
                auto* field=new QDoubleSpinBox;
                field->setObjectName(name);
                field->setDecimals(6);
                field->setRange(minimum,1.e9);
                field->setSpecialValueText(tr("From profile"));
                field->setSuffix(" mm");
                field->setValue(initial.value_or(minimum));
                field->setKeyboardTracking(false);
                limits->addWidget(new QLabel(label));
                limits->addWidget(field);
                connect(field,&QDoubleSpinBox::valueChanged,this,[this]{confirmation.clear();show_submission_error({});});
                return field;
            };
            minimum_length=add_limit(tr("Minimum piece length"),"routeMinimum",0.,original.route->minimum_mm);
            maximum_length=add_limit(tr("Maximum piece length"),"routeMaximum",0.,original.route->maximum_mm);
            open_tees=new QCheckBox(tr("Open tee branches"));
            open_tees->setObjectName("routeOpenTees");
            open_tees->setChecked(original.route->open_tees);
            limits->addWidget(open_tees);
            connect(open_tees,&QCheckBox::toggled,this,[this]{confirmation.clear();show_submission_error({});});
            auto* include=new QToolButton;
            remove_orphans=new QPushButton(tr("Remove unassigned elbows"));
            remove_orphans->hide();global->addWidget(remove_orphans);
            connect(remove_orphans,&QPushButton::clicked,this,[this]{
                std::erase_if(bends,[&](const auto& e){return missing_elbow(e);});
                remove_orphans->hide();calculate();
                if(modes->currentIndex()==0&&selection_changed)selection_changed();
            });
            remove_orphan_sets=new QPushButton(tr("Remove unassigned flange sets"));
            remove_orphan_sets->setObjectName("routeRemoveOrphanSets");
            remove_orphan_sets->hide();global->addWidget(remove_orphan_sets);
            connect(remove_orphan_sets,&QPushButton::clicked,this,[this]{
                std::erase_if(flange_sets,[&](const auto& s){return missing_set(s);});
                remove_orphan_sets->hide();calculate();
                if(modes->currentIndex()==0&&selection_changed)selection_changed();
            });
            include->setObjectName("routeFittings");
            include->setPopupMode(QToolButton::InstantPopup);
            fittings=new QMenu(include);
            include->setMenu(fittings);
            std::set<std::string> pending(original.route->included.begin(),original.route->included.end());
            auto offer_component=[&](const std::string& id,const QString& name){
                auto* item=fittings->addAction(name);
                item->setCheckable(true);item->setChecked(pending.erase(id)>0);
                item->setData(QString::fromStdString(id));
            };
            std::set<std::string> generated;
            for(const auto& frame:doc.frames)for(const auto& p:frame.positions)generated.insert(p.occurrence);
            int number=0;
            for(const auto& component:doc.components){
                ++number;
                if(component.derived_copy||component.source_kind==assembly::ComponentSourceKind::Pattern||
                   generated.contains(component.occurrence_id)||component.suppressed)continue;
                offer_component(component.occurrence_id,QString::number(number)+"  ·  "+QString::fromStdString(component.name));
            }
            while(!pending.empty()){
                const auto id=*pending.begin();
                offer_component(id,tr("Unavailable component")+"  ·  "+QString::fromStdString(id));
            }
            const auto update_count=[this,include]{
                int count=0;
                for(auto* item:fittings->actions())if(item->isChecked())++count;
                include->setText(tr("Include fittings (%1)").arg(count));
                confirmation.clear();show_submission_error({});
            };
            include->setEnabled(!fittings->isEmpty());
            connect(fittings,&QMenu::triggered,this,[this,update_count](QAction* item){
                if(!item->isChecked()){
                    const auto id=item->data().toString().toStdString();
                    std::erase_if(stations,[&](const auto& s){return s.occurrence==id;});
                }
                update_count();calculate();
                if(!view->node_mode&&view->selected>=0)update_sets();
            });
            update_count();
            limits->addWidget(include);
            limits->addStretch();
            global->addLayout(limits);
            find_matches->hide();accept_pairs->hide();
        }else{
            auto* row=new QHBoxLayout;
            row->addWidget(new QLabel(tr("Stock division")));
            division=new QComboBox;
            division->setObjectName("frameStockDivision");
            division->addItems({tr("No division"),tr("Equal lengths"),tr("Full lengths and remainder")});
            division->setCurrentIndex(original.division?(original.division->equal?1:2):0);
            connect(division,&QComboBox::currentIndexChanged,this,[this]{
                confirmation.clear();show_submission_error({});
                if(!view->members.empty()){elbow_error.clear();preview_division();refresh();}
            });
            row->addWidget(division);
            row->addStretch();
            global->addLayout(row);
        }
        auto* tools=new QHBoxLayout;
        global->addLayout(tools);
        tools->addWidget(new QLabel(tr("All members")));
        whole_section->setObjectName("frameAllSection");
        whole_section->setPlaceholderText(tr("Choose profile…"));
        whole_section->setMinimumContentsLength(12);
        whole_section->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        const auto& initial=original.positions.empty()?defaults.section.stock:original.positions.front().section;
        variants(whole_section,QString::fromStdString(initial));
        whole_turn->setChecked(!original.positions.empty()&&original.positions.front().quarter_turn);
        all->setObjectName("frameAssignAll");
        auto* choose=browse(whole_section,"frameBrowseAll");
        choose->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        choose->setText(tr("Choose profile…"));
        tools->addWidget(whole_section,1);tools->addWidget(choose);
        tools->addWidget(whole_turn);tools->addWidget(all);
        modes->addTab(overview,tr("Network"));
        back->setObjectName("frameBack");
        modes->setCornerWidget(back,Qt::TopRightCorner);
        view->overview=[this]{
            if(modes->currentIndex()==0)network();
            else modes->setCurrentIndex(0);
        };
        connect(back,&QPushButton::clicked,this,view->overview);
        find_matches->setObjectName("frameFind");
        accept_pairs->setObjectName("frameUse");
        tools->addWidget(fit_all);
        tools->addWidget(find_matches);tools->addWidget(accept_pairs);
        modes->addTab(solver,tr("Properties"));
        body->addWidget(modes);
        rows->setObjectName("framePositions");
        rows->setColumnCount(original.route?10:11);
        rows->setHorizontalHeaderLabels({tr("Position"),tr("Section"),tr("Profile rotation"),tr("Blank [mm]"),
            tr("Side 1 [mm]"),tr("Side 2 [mm]"),tr("Assigned part"),tr("Match"),tr("Height offset"),{}});
        editor_rows->setObjectName("frameEditorRows");
        for(auto* table:{rows,editor_rows}){
            table->setSelectionBehavior(QAbstractItemView::SelectRows);
            table->setSelectionMode(QAbstractItemView::SingleSelection);
            table->setEditTriggers(QAbstractItemView::NoEditTriggers);
            table->verticalHeader()->hide();
            table->verticalHeader()->setDefaultSectionSize(34);
            table->horizontalHeader()->setMinimumSectionSize(102);
            table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            table->hide();
            body->addWidget(table,1);
        }
        auto* header=rows->horizontalHeader();
        header->setMinimumSectionSize(34);
        if(!original.route){
            rows->setHorizontalHeaderItem(active_column,new QTableWidgetItem(tr("Aktivní")));
            header->moveSection(active_column,1);
            header->setSectionResizeMode(active_column,QHeaderView::ResizeToContents);
        }
        header->setSectionResizeMode(9,QHeaderView::Fixed);header->resizeSection(9,34);
        for(int col:{0,2,3,4,5,6,8})header->setSectionResizeMode(col,QHeaderView::ResizeToContents);
        status->setObjectName("frameStatus");status->setWordWrap(true);
        body->addWidget(status);
        connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){inspect(item);});
        connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem* item,int){
            if(busy||original.route||item->parent()!=segments||view->members.empty())return;
            const int i=segments->indexOfChild(item);
            if(item->checkState(0)!=run_state(i))toggle_run(i,item->checkState(0)==Qt::Checked);
        });
        connect(rows,&QTableWidget::cellClicked,this,[this](int row,int column){if(column!=active_column)inspect(segments->child(row));});
        connect(rows,&QTableWidget::cellActivated,this,[this](int row,int column){if(column!=active_column&&!modes->currentIndex())inspect(segments->child(row));});
        connect(editor_rows,&QTableWidget::currentCellChanged,this,[this](int row){
            if(busy||row<0||!view->node_mode)return;
            view->selected=int(source_at(row));view->update();detail->update();
            if(selection_changed)selection_changed();
        });
        connect(modes,&QTabWidget::currentChanged,this,[this](int tab){
            if(busy)return;
            if(!tab){network();refresh();return;}
            inspect(segments->child(std::clamp(rows->currentRow(),0,segments->childCount()-1)));
        });
        view->choose_line=view->choose_member=[this](int i){inspect(segments->child(i));};
        view->choose_node=[this](int i){
            for(int j=0;j<nodes->childCount();++j)
                if(nodes->child(j)->data(0,Qt::UserRole).toInt()==i)return inspect(nodes->child(j));
        };
        connect(profile,&QComboBox::currentIndexChanged,this,[this](int index){
            if(busy||view->node_mode||view->selected<0||index<0)return;
            assign_section(view->selected,profile->currentData().toInt());
        });
        connect(whole_section,&QComboBox::currentIndexChanged,this,[this](int index){
            if(index<0||!view->members.empty())return;
            defaults.section=stock.at(whole_section->currentData().toInt());
            defaults.quarter_turn=whole_turn->isChecked();
            if(view->graph.lines.empty())return;
            all->setEnabled(true);find_matches->setEnabled(true);
            modes->setTabEnabled(1,true);
            prefer_section_cuts();
            calculate();network();
        });
        connect(whole_turn,&QCheckBox::toggled,this,[this](bool on){
            if(view->members.empty())defaults.quarter_turn=on;
        });
        connect(all,&QPushButton::clicked,this,[this]{
            if(whole_section->currentIndex()<0)return;
            defaults.section=stock.at(whole_section->currentData().toInt());defaults.set_angle(whole_turn->isChecked()?90.:0.);
            for(auto& [key,s]:edits){s.section=defaults.section;s.set_angle(defaults.angle());}
            prefer_section_cuts(all_joints);
            calculate();network();
        });
        connect(find_matches,&QPushButton::clicked,this,[this]{
            suggestions=fr::find_matches(view->members);accept_pairs->setEnabled(true);refresh();
        });
        connect(accept_pairs,&QPushButton::clicked,this,[this]{
            if(suggestions.size()!=view->members.size())return;
            pairs.clear();orientations.clear();
            for(std::size_t i=0;i<suggestions.size();++i)if(i!=suggestions[i]){
                const auto& m=view->members[i];
                const auto& master=view->members[suggestions[i]];
                pairs[m.position]=master.position;
                orientations[m.position]=fr::match(master,m).value().orientation();
            }
            confirmation.clear();suggestions.clear();accept_pairs->setEnabled(false);refresh();
        });
        rebuild();
    }
};
}

static void refresh_frame_copies(assembly::AssemblyDocument& next,const kernel::OcctKernel& engine,const std::string& id){
    const auto& calculated=*std::ranges::find(next.frames,id,&assembly::FrameDefinition::id);
    if(std::ranges::any_of(next.components,[&](const auto& c) {
        return c.derived_copy&&std::ranges::any_of(calculated.positions,[&](const auto& p) {
            const auto& ids=c.derived_copy->source_ids;
            return std::ranges::find(ids,p.occurrence)!=ids.end();
        });
    }))next.calculate_derived_copies(engine);
}

bool change_frame_suppression(workspace::Workspace& live,const kernel::OcctKernel& engine,const FileManagerPreferences& preferences,
                              const std::string& document,const std::string& occurrence,bool suppressed){
    auto* owner=live.open_assembly(document);
    if(!owner)return false;
    const auto& doc=owner->session.document();
    for(const auto& frame:doc.frames){
        if(frame.route||frame.unresolved)continue;
        std::string run;
        fr::visit_stock(frame,[&](const auto& id,const auto& piece){if(piece==occurrence)run=id;});
        if(run.empty())continue;
        const auto* part=doc.find_occurrence(occurrence);
        if(!part||part->suppressed==suppressed)return false;
        auto next=doc;
        auto state=suppressed?fr::Activity::Suppressed:fr::Activity::Active;
        if(frame.division){
            // The Tree still addresses a single manufactured piece. Re-cut
            // neighbours only when the last piece leaves or the first returns.
            std::set<std::string> siblings;
            fr::visit_stock(frame,[&](const auto& id,const auto& piece){
                if(id==run&&piece!=occurrence)siblings.insert(piece);
            });
            if(std::ranges::any_of(doc.components,[&](const auto& c){
                return !c.suppressed&&siblings.contains(c.occurrence_id);
            }))return false;
            if(!suppressed&&!siblings.empty())state=fr::Activity::Partial;
        }
        // A Tree action edits only this published frame. Do not silently
        // import pending changes to unrelated Sketches, cuts or welds.
        auto lines=fr::published_lines(frame.design_positions());
        if(std::ranges::any_of(frame.design_positions(),[](const auto& p){return p.height_offset_mm!=0.;})){
            std::map<fr::Draft::SourceKey,fr::Point> normals;
            for(const auto& sk:fr::sketch_sources(live,document))for(const auto& line:sk.lines)
                normals.emplace(fr::Draft::key(line),line.sketch_normal);
            for(auto& line:lines)if(auto n=normals.find(fr::Draft::key(line));n!=normals.end())line.sketch_normal=n->second;
        }
        fr::SourceLines sources;
        for(const auto& line:lines)sources.emplace(fr::Draft::key(line),&line);
        fr::StockPaths paths;
        fr::Output output;
        try{
            fr::refresh_frame(live,owner->path,engine,next,frame,sources,[&]() -> const fr::StockPaths& {
                load_sections(preferences,paths);return paths;
            },output,{{run,state}});
            if(state==fr::Activity::Partial){
                auto* piece=next.find_occurrence(occurrence);
                if(!piece)throw std::runtime_error("Frame source changed.");
                piece->suppressed=suppressed;
                next.calculate_placement_references();
            }
            refresh_frame_copies(next,engine,frame.id);
        }catch(const std::exception& e){
            qWarning()<<"Frame suppression:"<<e.what();
            throw std::runtime_error("Cannot create frame parts. Check the sections, cuts and output folder.");
        }
        output.commit(live,*owner,std::move(next));
        return true;
    }
    return false;
}

QString frame_regeneration_message(const std::exception& error){
    if(std::string_view(error.what())=="Invalid tee opening.")
        return QObject::tr("Check the tee position and bore. The opening must fit within one straight pipe and must not exceed its bore.");
    if(dynamic_cast<const fr::FittingClearanceError*>(&error)||std::string_view(error.what())=="No matching elbow."||std::string_view(error.what())=="No matching flange set.")
        return elbow_message(error);
    return {};
}

void regenerate_with_frames(workspace::Workspace& live,const kernel::OcctKernel& engine,const std::string& id,
        const workspace::PartCalculationPolicy& policy,const FileManagerPreferences& preferences){
    std::vector<std::unique_ptr<fr::Output>> pending;
    workspace::AssemblyState::SourceAppearanceHistory group;
    const auto owner_id=id;
    workspace::regenerate_assembly(live,engine,id,policy,[&](workspace::Workspace& staged,assembly::AssemblyDocument& next){
        try{
            auto sources=fr::sketch_sources(staged,id,&next);
            if(std::ranges::any_of(next.frames,[](const auto& f){return f.route.has_value();}))
                fr::append_route_sources(sources,next);
            fr::SourceLines lines;
            for(const auto& sk:sources)for(const auto& line:sk.lines)lines.emplace(fr::Draft::key(line),&line);
            std::optional<fr::StockPaths> paths;
            const auto catalogue=[&]() -> const fr::StockPaths& {
                if(!paths)load_sections(preferences,paths.emplace());
                return *paths;
            };
            const auto path=staged.open_assembly(id)->path;
            for(const auto& saved:next.frames){
                auto files=std::make_unique<fr::Output>();
                if(fr::refresh_frame(staged,path,engine,next,saved,lines,catalogue,*files))
                    pending.push_back(std::move(files));
            }
            for(auto& files:pending)files->apply(staged,owner_id,group);
            return !pending.empty();
        }catch(const std::exception& e){
            const std::string_view why=e.what();
            if(dynamic_cast<const fr::FittingClearanceError*>(&e)||why=="No matching elbow."||
               why=="Frame source changed."||why=="Save the assembly first."||
               why.starts_with("Missing sketch geometry."))throw;
            qWarning()<<"Frame regeneration:"<<e.what();
            throw std::runtime_error("Cannot create frame parts. Check the sections, cuts and output folder.");
        }
    });
    // The full Assembly calculation has succeeded, including cuts and welds.
    if(!group.sources.empty())fr::Output::link(*live.open_assembly(owner_id),std::move(group));
    for(auto& output:pending)output->committed=true;
}

void AssemblyWorkspaceWindow::show_frame_layout(const std::string& frame_id,bool routing){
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
    if(routing)saved.route.emplace();
    if(saved.route){
        try{fr::append_route_sources(sources,state->session.document());}
        catch(const std::exception&){state_->setText(tr("Check the working plane and overlapping segments."));return;}
    }
    auto publish=[this,id,identity=state->runtime_identity,generation=state->session.data_generation()]
            (assembly::FrameDefinition frame,std::span<const fr::Member> members,const fr::StockPaths& paths,
             int errors,const fr::Activities& changes,workspace::ModelingConfirmation& confirmation){
        auto* current=workspace_.open_assembly(id);
        if(!current||current->runtime_identity!=identity||current->session.data_generation()!=generation||
           id!=workspace_.active_document_id())throw std::runtime_error("Frame source changed.");
        if(current->path.empty()||!std::filesystem::is_regular_file(current->path))
            throw std::runtime_error("Save the assembly first.");
        workspace::ModelingConfirmationAttempt attempt(confirmation,workspace_,id);
        auto next=current->session.document();
        fr::Output output;
        attempt.validate_frame(frame,[&]{
            if(errors)throw std::runtime_error("Invalid planar frame layout");
            try {
                if(frame.route)fr::prepare_route(workspace_,current->path,kernel_,next,frame,paths,members,output);
                else fr::prepare_frame(workspace_,current->path,kernel_,next,frame,paths,members,output,changes);
                // A direct edit publishes its dependent copies in the same transaction.
                refresh_frame_copies(next,kernel_,frame.id);
            }
            catch(const std::invalid_argument& error){throw std::runtime_error(error.what());}
        });
        if(attempt.accepted(frame.id)){
            // The first attempt's partial files were discarded with its Output.
            // Retain the last valid occurrences and their source stamps on edit.
            frame.unresolved=true;
            auto row=std::ranges::find(next.frames,frame.id,&assembly::FrameDefinition::id);
            if(frame.route||frame.division){
                auto& runs=frame.route?frame.route->runs:frame.division->runs;
                runs=std::move(frame.positions);
                if(row!=next.frames.end())frame.positions=row->positions;
                else frame.positions.clear();
            }
            if(row==next.frames.end())next.frames.push_back(std::move(frame));
            else if(*row==frame)return;
            else *row=std::move(frame);
        }
        output.commit(workspace_,*current,std::move(next));
    };
    const auto prefix=workspace_.active_occurrence_path();
    auto* dialog=new FrameDialog(this,application_settings_,
        [this](const QString& path){return file_manager_native_parameters(path);},std::move(sources),prefix,std::move(saved),publish,state->session.document(),
        [this,id,frame_id](const std::string& component){
            const auto* opened=workspace_.open_assembly(id);
            if(!opened)fr::invalid_seat();
            return fr::station_ports(workspace_,opened->session.document(),frame_id,component);
        });
    dialog->neighbours=[this,id,frame_id]{
        return fr::NeighbourPlanes(workspace_,workspace_.open_assembly(id)->session.document(),frame_id);
    };
    properties_dialog_=dialog;properties_dialog_instance_path_=prefix;
    tree_->setProperty("commandSelectionActive",true);
    // A previous face/point filter would reject every layout source even
    // though the command has installed its own, narrower eligibility filter.
    const auto previous_filter=viewer_->selection_filter();
    const auto set_filter=[this](viewer::SelectionFilter filter){
        const QSignalBlocker blocker(selection_filter_combo_);
        selection_filter_combo_->setCurrentIndex(int(filter));
        viewer_->set_selection_filter(filter);
    };
    // Capture the ordinary selection before installing the command filter.
    // Reuse the same occurrence-scoped source checks for preselection.
    if(frame_id.empty()&&!routing){
        const auto rows=tree_->selectedItems();
        if(!rows.empty()){
            for(auto* row:rows)dialog->pick_tree(row);
        }else if(const auto c=viewer_->confirmed_candidate())dialog->pick(*c);
    }
    viewer_->clear_selection();
    if(previous_filter!=viewer::SelectionFilter::Curves)set_filter(viewer::SelectionFilter::All);
    connect(tree_,&QTreeWidget::itemClicked,dialog,[this,dialog](QTreeWidgetItem* item,int){
        if(properties_dialog_==dialog)dialog->pick_tree(item);
    });
    viewer_->set_selection_contract({viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,viewer::CandidateKind::Edge});
    viewer_->set_candidate_filter([dialog](const auto& c){return dialog->offer(c)!=nullptr;},false);
    dialog->connect_height_drag(viewer_);
    dialog->selection_changed=[this,dialog,prefix]{
        viewer_->clear_selection();
        viewer_->set_constraint_reference_highlights({},dialog->highlights());
        auto edges=dialog->selected_wire();
        auto handle=dialog->height_handle();
        if(!prefix.empty()&&!edges.empty()){
            const auto path=assembly::InstancePath::decode(prefix);
            const auto to_scene=[&](auto p){
                return workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);
            };
            for(auto& e:edges)for(auto& p:e.points)p=to_scene(p);
            if(handle){
                const auto tip=to_scene(kernel::dimension_add(handle->origin,handle->direction));
                handle->origin=to_scene(handle->origin);
                handle->direction=kernel::dimension_unit(kernel::dimension_sub(tip,handle->origin));
            }
        }
        viewer_->set_extent_manipulator(std::move(handle));
        viewer_->set_transient_edges(std::move(edges));
    };
    feature_reference_pick_=[this,dialog](const auto& c){dialog->pick(c);viewer_->clear_selection();};
    feature_reference_end_=[dialog]{dialog->finish_input();};
    connect(dialog,&QDialog::finished,this,[this,dialog,previous_filter,set_filter](int result){
        set_filter(previous_filter);
        dialog->selection_changed={};feature_reference_pick_={};feature_reference_end_={};
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
        viewer_->set_extent_manipulator_callbacks({},{},{});
        viewer_->set_extent_manipulator(std::nullopt);
        viewer_->set_transient_edges({});
        viewer_->set_constraint_reference_highlights({},{});viewer_->set_candidate_filter({});
        viewer_->clear_selection();tree_->setProperty("commandSelectionActive",false);
        if(result==QDialog::Accepted)refresh_tabs();
        preserve_view_on_refresh_=true;refresh_scene();
        update_application_actions();rebuild_application_toolbar();
    });
    update_application_actions();rebuild_application_toolbar();dialog->show();
    dialog->selection_changed();
}
void AssemblyWorkspaceWindow::dissolve_frame(const std::string& id){
    auto* state=workspace_.open_assembly(workspace_.active_document_id());
    if(!state||properties_dialog_||!active_sketch_id_.empty())return;
    auto next=state->session.document();
    const auto frame=std::ranges::find(next.frames,id,&assembly::FrameDefinition::id);
    if(frame==next.frames.end())return;
    for(const auto& p:frame->positions)if(!p.master.empty())
        next.frame_copy_origins[p.occurrence]=p.master;
    assembly::dissolve_frame_sources(next,*frame);
    next.frames.erase(frame);
    try {state->session.commit(std::move(next));}
    catch(const std::exception& e){QMessageBox::warning(this,tr("Dissolve frame"),tr(e.what()));return;}
    preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
}
} // namespace zima::app
