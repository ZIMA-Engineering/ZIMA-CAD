#include "assembly_workspace_window.hpp"
#include "playback_controls.hpp"
#include "print_workspace.hpp"
#include "workspace/workspace_internal.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/cam/press_brake_geometry.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/press_brake_profile.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/workspace/press_brake_station.hpp>
#include <QClipboard>
#include <QGuiApplication>
#include <QCheckBox>
#include <QQuaternion>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTabBar>
#include <QThread>
#include <QThreadPool>
#include <zima/ui/operation_bubble.hpp>
#include <zima/ui/operation_elapsed.hpp>
#include <QTimer>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::app {
using namespace workspace_detail;
namespace {
namespace pb=cam::brake;
using Study=document::BrakeStudy;
using Station=document::BrakeStation;
struct Source { QString name; pb::Strip strip; };
struct ToolSource {std::string id; QString name; kernel::BodySnapshot snapshot;};
struct Work {
    std::map<std::size_t,pb::ToolMeshes> meshes;
    std::atomic<bool> stop{},done{},forward{},preparing{};
    std::atomic<unsigned> trials{},checked{};
    pb::Plan plan;
};
Station standard_station(double width){
    const auto id=kernel::make_stable_id();
    return {id,{{id+"-P","slim-punch","",-.5*width,width,false}},
               {{id+"-V","die-78","",-.5*width,width,false}},16.,.5,1.,35.};
}
namespace stock=workspace::brake_station;
using stock::setup;
pb::DeepPunch deep_punch(const std::string& id){
    if(id=="deep-80-r3-h163")return pb::DeepPunch::H163;
    if(id=="deep-85-r3-h250")return pb::DeepPunch::H250;
    return pb::DeepPunch::None;
}
pb::Tooling tooling(const pb::Setup& set,const Station& station,const std::vector<ToolSource>& solids,
                      const pb::Strip& strip,const std::string& machine){
    const auto resolve=[&](const std::string& ref,const std::string& standard)->std::optional<pb::Solid>{
        if(ref==standard)return {};
        if(!ref.starts_with("body:")||ref.substr(5)==strip.body_id)throw std::invalid_argument("Invalid press brake setup.");
        const auto it=std::ranges::find(solids,ref.substr(5),&ToolSource::id);
        if(it==solids.end())throw std::invalid_argument("Invalid press brake setup.");
        return pb::Solid{it->id,kernel::read_calculated_body_shape(it->snapshot.get())};
    };
    pb::Tooling tools;
    if(machine==pb::prototype_id)tools.backgauge=pb::prototype_gauge;
    tools.die_half_width_mm=std::max(20.,set.opening_mm*.5+10.);
    tools.height_mm=std::max(60.,set.opening_mm);
    tools.slim_punch=station.punches.front().source=="slim-punch";
    tools.die78=station.dies.front().source=="die-78";
    tools.gooseneck=station.punches.front().source=="gooseneck-78";
    tools.deep=deep_punch(station.punches.front().source);
    if(!tools.slim_punch&&!tools.gooseneck&&tools.deep==pb::DeepPunch::None)tools.punch=resolve(station.punches.front().source,"ideal-punch");
    if(!tools.die78)tools.die=resolve(station.dies.front().source,"ideal-die");
    if(stock::segmented(station.punches)){
        tools.layout=stock::read(station.punches).value();
        for(const auto& item:station.punches)tools.segment_ids.push_back(item.id);
    }
    if(!machine.empty()&&machine!=pb::prototype_id){
        if(machine==station.punches.front().source||machine==station.dies.front().source)
            throw std::invalid_argument("Invalid press brake setup.");
        tools.bed.push_back(resolve(machine,"").value());
    }
    return tools;
}
bool supported(const Station& s){
    return !s.punches.empty()&&stock::read(s.punches)&&s.dies.size()==1&&(s.punches[0].source=="slim-punch"||s.punches[0].source=="ideal-punch"||s.punches[0].source=="gooseneck-78"||deep_punch(s.punches[0].source)!=pb::DeepPunch::None||s.punches[0].source.starts_with("body:"))&&
        (s.dies[0].source=="die-78"||s.dies[0].source=="ideal-die"||s.dies[0].source.starts_with("body:"))&&s.dies[0].variant.empty()&&
        !s.punches[0].reverse&&!s.dies[0].reverse;
}
// Only the player uses triangles. It takes the same pose used for collision
// checks. Tool meshes are stationary or translated with the ram.
struct Visibility {
    bool punch,die,frame;
};
// Position the gauge before front loading. Its faces stay at X through
// forming, then the beam retreats as the ram rises.
void draw_gauge(kernel::ViewerMesh& mesh,const pb::Backgauge& gauge,double x){
    for(const auto& block:gauge.blocks(x)){
        const auto z=.5*(block.low.z+block.high.z);
        const auto box=[&](double x0,double x1,double bottom,double top,double half){
            std::array<kernel::Vec3,8> corners;
            unsigned n=0;
            for(double end:{z-half,z+half})for(double y:{bottom,top})for(double along:{x0,x1})
                corners[n++]={along,y,end};
            constexpr unsigned faces[][4]={{0,2,3,1},{4,5,7,6},{0,1,5,4},{2,6,7,3},{0,4,6,2},{1,3,7,5}};
            for(auto& q:faces){
                // Keep face normals separate at the sharp edges of the bars.
                const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
                for(auto j:q)mesh.vertices.push_back(corners[j]);
                for(auto i:{0,1,2,0,2,3})mesh.triangles.push_back(base+i);
                for(int i=0;i<2;++i)mesh.triangle_references.push_back({"gauge",std::to_string(base),{}});
            }
        };
        box(block.low.x,block.high.x,block.low.y,block.high.y,.5*(block.high.z-block.low.z));
    }
}
kernel::ViewerMesh scene(const pb::Strip& strip,const pb::Placement& p,const pb::ToolMeshes& tools,
                         const std::string& bend,Visibility visible,const pb::Witness* contact=nullptr){
    kernel::ViewerMesh mesh;
    const auto involved=[&](std::string_view id){
        return contact&&(id==contact->first||id==contact->second);
    };
    const auto append=[&](const kernel::ViewerMesh& source,double lift){
        const auto offset=static_cast<std::uint32_t>(mesh.vertices.size());
        for(auto point:source.vertices){point.y+=lift;mesh.vertices.push_back(point);}
        for(auto idx:source.triangles)mesh.triangles.push_back(offset+idx);
        for(std::size_t n=0;n<source.triangle_references.size();++n){
            const auto& face=source.triangle_references[n];
            if(contact&&involved(std::string_view(face.semantic_key).substr(0,face.semantic_key.rfind('/'))))
                mesh.triangle_references.push_back({"collision",face.semantic_key,{}});
            else mesh.triangle_references.push_back(face);
        }
    };
    if(visible.die){
        if(contact)append(tools.bed,0.);
        else mesh=tools.bed;
    }
    if(visible.frame)append(tools.frame,0.);
    if(visible.punch)append(tools.ram,p.punch_y);
    const double g=strip.gauge_mm*.5;
    for(std::size_t n=0;n<p.stations.size();++n){
        const auto& row=p.stations[n];
        const auto segments=std::max(strip.converted&&n%2?60:1,static_cast<int>(std::ceil(std::abs(row.turn)*36.)));
        const auto face=[&](unsigned a,unsigned b,unsigned c,unsigned d,unsigned side){
            mesh.triangles.insert(mesh.triangles.end(),{a,b,c,a,c,d});
            const auto key=strip.bands[n].id+"/"+std::to_string(side);
            const auto* owner=involved(strip.bands[n].id)?"collision":strip.bands[n].id==bend?"bend":"sheet";
            for(int i=0;i<2;++i)mesh.triangle_references.push_back({owner,key,{}});
        };
        for(int i=0;i<=segments;++i){
            const double w=.5*p.width(strip,n,double(i)/segments);
            const auto at=[&](double d,double z){return p.point(n,double(i)/segments,d,z);};
            const auto k=static_cast<std::uint32_t>(mesh.vertices.size());
            mesh.vertices.insert(mesh.vertices.end(),{at(-g,-w),at(g,-w),at(g,w),at(-g,w)});
            if(i==0&&(n==0||strip.four_wall_box))face(k,k+3,k+2,k+1,4);
            if(i==segments&&(n+1==p.stations.size()||strip.four_wall_box))face(k,k+1,k+2,k+3,5);
            if(i)for(unsigned j=0;j<4;++j){
                const auto next=(j+1)%4;
                face(k-4+j,k-4+next,k+next,k+j,j);
            }
        }
    }
    return mesh;
}
class BrakeDialog final:public ui::PropertiesSubWindow, private PlaybackControls {
    Study draft_;
    bool playback_only_{};
    // Reconcile profile width and bend identities only in a private draft.
    // Opening and confirming old Properties must not silently discard locks.
    std::optional<Study> saved_,shown_;
    std::optional<pb::Obstruction> obstruction_;
    std::vector<Source> sources_;
    std::vector<ToolSource> solids_;
    QComboBox *upper_{},*lower_{},*machine_{},*speed_{};
    QCheckBox *show_punch_{},*show_die_{},*show_frame_{};
    Visibility visibility()const{return {show_punch_->isChecked(),show_die_->isChecked(),show_frame_->isChecked()};}
    std::function<bool(const Study&)> commit_;
    QLineEdit* name_{};
    QComboBox* segments_{};
    QDoubleSpinBox* space_{};
    QCheckBox* single_{};
    QPushButton* copy_{};
    std::vector<pb::Backgauge> stops_;
    double until_{1.};
    QComboBox *body_{},*station_{};
    QDoubleSpinBox *span_{},*shoulder_{},*nose_{},*lift_{},*gap_{};
    QLabel *message_{},*phase_{},*note_{};
    QTableWidget* order_{};
    QPushButton *run_{},*add_{},*remove_{},*prev_{},*next_{};
    viewer::MeshView* view_{};
    std::vector<std::pair<QLabel*,const char*>> labels_;
    QTimer poll_,tick_;
    ui::OperationBubble* bubble_{};
    QLabel* progress_{};
    QElapsedTimer calculation_;
    void show_progress(){
        const auto text=work_->preparing?tr("Preparing playback…"):
            work_->forward?tr("Verifying bends · %1 checks completed").arg(work_->checked.load()):
            tr("Finding bend order · %1 trials").arg(work_->trials.load());
        const auto message=ui::operation_elapsed_text(text,calculation_.elapsed());
        if(progress_->text()!=message)progress_->setText(message);
        const int available=std::max(100,view_->width()-60);
        progress_->setMaximumWidth(available);
        progress_->setWordWrap(progress_->fontMetrics().horizontalAdvance(message)>available);
        bubble_->adjustSize();
        bubble_->move(view_->rect().center()-bubble_->rect().center());
        bubble_->show();bubble_->raise();
    }
    QElapsedTimer clock_;
    std::shared_ptr<Work> work_;
    std::vector<pb::Operation> plan_;
    std::shared_ptr<const Work> result_;
    // Keep the intended span while the user assembles a partial punch.
    std::map<std::string,double> target_spans_;
    double cursor_{},from_{};
    bool filling_{};
    const char* status_key_{};
    void report(const char* key){
        status_key_=key;message_->setText(tr(key));
    }
    const pb::Strip& strip()const{return sources_.at(body_->currentIndex()).strip;}
    QString tooling_name(int i)const{return tr("Tool")+" "+QString::number(i+1);}
    QString bend_name(std::size_t i)const{
        const auto& b=strip().bands[i];
        const auto label=!strip().returns.empty()&&i>=9?tr("Return %1").arg(1+(i-9)/2):QString::number(1+i/2);
        return QString("%1   %2°").arg(label).arg(locale().toString(b.turn_rad*180./std::numbers::pi,'f',1));
    }
    void invalidate(){
        if(filling_)return;
        if(work_)work_->stop=true;
        bubble_->hide();
        work_.reset();poll_.stop();tick_.stop();plan_.clear();result_.reset();
        obstruction_.reset();stops_.clear();
        view_->set_mesh({});phase_->clear();
        report("Check the bend order before playback.");
        run_->setText(tr("Calculate"));
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(body_->currentIndex()>=0);
        transport(false);
    }
    void transport(bool enabled){
        for(auto* a:{play_,pause_,stop_})a->setEnabled(enabled);
        timeline_->setEnabled(enabled);copy_->setEnabled(enabled);single_->setEnabled(enabled);
        copy_->setToolTip(enabled?sequence():QString());
        speed_->setEnabled(enabled);
        for(auto* b:{next_,prev_})b->setEnabled(enabled);
        if(!enabled){timeline_->setValue(0);time_->clear();}
    }
    void populate_order(){
        const QSignalBlocker block(order_);
        order_->setRowCount(0);
        if(body_->currentIndex()<0)return;
        for(std::size_t i=0;i<draft_.order.size();++i){
            auto& step=draft_.order[i];
            const int r=order_->rowCount();order_->insertRow(r);
            auto* bend=new QComboBox(order_);
            for(std::size_t j=0;j<strip().bands.size();++j)if(strip().bands[j].turn_rad!=0.)
                bend->addItem(bend_name(j),QString::fromStdString(strip().bands[j].id));
            bend->setCurrentIndex(bend->findData(QString::fromStdString(step.bend_id)));
            order_->setCellWidget(r,0,bend);
            auto* tool=new QComboBox(order_);
            for(int j=0;j<int(draft_.stations.size());++j)
                tool->addItem(tooling_name(j),QString::fromStdString(draft_.stations[j].id));
            tool->setCurrentIndex(tool->findData(QString::fromStdString(step.station_id)));
            order_->setCellWidget(r,1,tool);
            auto* reverse=new QCheckBox(order_);reverse->setChecked(step.reverse);
            auto* lock=new QCheckBox(order_);lock->setChecked(step.locked);
            order_->setCellWidget(r,2,reverse);order_->setCellWidget(r,3,lock);
            connect(bend,&QComboBox::activated,this,[this,i,bend]{
                const auto chosen=bend->currentData().toString().toStdString();
                for(auto& step:draft_.order)if(step.bend_id==chosen){
                    std::swap(step,draft_.order[i]);draft_.order[i].locked=true;break;
                }
                invalidate();populate_order();
            });
            connect(tool,&QComboBox::activated,this,[this,i,tool]{
                draft_.order[i].station_id=tool->currentData().toString().toStdString();
                draft_.order[i].locked=true;invalidate();populate_order();
            });
            connect(reverse,&QCheckBox::toggled,this,[this,i](bool on){draft_.order[i].reverse=on;draft_.order[i].locked=true;invalidate();populate_order();});
            connect(lock,&QCheckBox::toggled,this,[this,i](bool on){draft_.order[i].locked=on;invalidate();});
        }
    }
    bool prototype()const{return draft_.machine==pb::prototype_id;}
    QString mm(double x)const{return locale().toString(std::abs(x)<.00005?0.:x,'f',4)+" mm";}
    double station_span(const Station& s)const{
        if(!strip().converted)return strip().width_mm;
        if(const auto it=target_spans_.find(s.id);it!=target_spans_.end())return it->second;
        const auto length=setup(s).punch_length_mm;
        double best=strip().punch_span(1);
        for(std::size_t n=3;n<strip().bands.size();n+=2){
            const auto span=strip().punch_span(n);
            if(std::abs(length-span)<std::abs(length-best))best=span;
        }
        return best;
    }
    QString layout_text(const pb::PunchLayout& layout,double span)const{
        if(layout.stock.empty())return tr("One piece")+" · "+mm(span);
        QStringList items;
        for(std::size_t n=0;n<layout.stock.size();++n){
            if(n==layout.split&&layout.gap_mm>0.)items<<"["+locale().toString(layout.gap_mm,'g',8)+"]";
            const auto& piece=pb::punch_stock[layout.stock[n]];
            const std::string_view type=piece.type;
            items<<QString::number(piece.length_mm)+(type=="left"?" L":type=="right"?" R":"");
        }
        return items.join(" + ")+" = "+locale().toString(layout.span(),'g',8)+" mm";
    }
    void show_layout(const Station& s){
        const QSignalBlocker block(space_);
        const auto row=stock::read(s.punches).value();
        segments_->clear();
        const bool available=s.punches.front().source=="slim-punch";
        segments_->setEnabled(available);
        const auto deep=deep_punch(s.punches.front().source)!=pb::DeepPunch::None;
        nose_->setEnabled(!deep);
        upper_->setToolTip(deep?tr("Prototype profile. Shoulder transitions are approximate. The holder is not modeled."):
            tr("XY section. Punch tip at the origin, body towards +Y. Centre the length on Z = 0."));
        segments_->addItem((available||deep||s.punches.front().source=="gooseneck-78")?layout_text(row,station_span(s)):QString("—"),-5);
        segments_->setToolTip(segments_->currentText());
        const auto suggestion=pb::suggest_punch(station_span(s));
        if(!suggestion.stock.empty()&&suggestion.gap_mm<25.)
            segments_->addItem(tr("Automatic")+" · "+layout_text(suggestion,station_span(s)),-1);
        if(!row.stock.empty()){
            segments_->addItem(tr("Remove last segment"),-2);
            segments_->addItem(tr("One piece")+" · "+mm(station_span(s)),-3);
        }
        for(std::size_t n=0;n<pb::punch_stock.size();++n){
            // Offer the second 25 only once the first one has been used.
            if(n==3&&std::ranges::find(row.stock,2)==row.stock.end())continue;
            auto next=row;
            next.stock.push_back(n);
            if(!next.valid())continue;
            const auto& item=pb::punch_stock[n];
            const std::string_view type=item.type;
            segments_->addItem("+ "+QString::number(item.length_mm)+" mm"+
                (type=="left"?" · "+tr("Left corner"):type=="right"?" · "+tr("Right corner"):""),int(n));
        }
        space_->setMaximum(pb::prototype_width_mm-(row.span()-row.gap_mm));
        space_->setValue(row.gap_mm);
        space_->setEnabled(row.stock.size()>1);
    }
    void change_layout(int action){
        if(filling_||station_->currentIndex()<0||action==-5)return;
        auto& s=draft_.stations.at(station_->currentIndex());
        auto layout=stock::read(s.punches).value();
        if(action==-1)layout=pb::suggest_punch(station_span(s));
        else if(action==-2&&!layout.stock.empty())layout.stock.pop_back();
        else if(action==-3)layout={};
        else if(action==-4)layout.gap_mm=space_->value();
        else if(action>=0)layout.stock.push_back(action);
        layout.centre_gap();
        stock::arrange(s.punches,layout,station_span(s));
        invalidate();show_layout(s);
    }
    bool uses_tilt()const{
        return std::ranges::any_of(plan_,[](const auto& step){return step.withdrawal.tilt_rad>0.;});
    }
    bool uses_shift()const{
        return std::ranges::any_of(plan_,[](const auto& step){return step.withdrawal.shift_mm>0.;});
    }
    QString exit_name(const pb::Withdrawal& w)const{
        if(w.shift_mm>0.)return tr("During retraction lift %1 and shift back %2, then pull forward %3")
            .arg(mm(w.raise_mm),mm(w.shift_mm),mm(w.pull_mm));
        if(!w.tilt_rad)return tr("Withdrawal");
        return tr("Lift %1 · tilt %2° · pull forward %3").arg(mm(w.raise_mm),
            locale().toString(w.tilt_rad*180./std::numbers::pi,'f',0),mm(w.pull_mm));
    }
    QString sequence()const{
        QStringList rows{name_->text()+" · "+machine_->currentText(),note_->text()};
        QStringList header{"#",tr("Bend angle"),tr("Reverse direction"),tr("Tool"),tr("Punch"),tr("Punch segments"),
            tr("Punch radius"),tr("V die"),tr("Shoulder spacing"),tr("Shoulder radius"),tr("Ram lift")};
        if(prototype())header<<tr("Backgauge")+" X"<<tr("Contact height")+" Y"<<"±Z";
        const auto show_exit=uses_tilt()||uses_shift();
        if(show_exit)header<<tr("Withdrawal");
        rows<<header.join('\t');
        const auto tool_name=[](const QComboBox* box,const auto& tool){
            return box->itemText(box->findData(QString::fromStdString(tool.source)));
        };
        for(std::size_t i=0;i<plan_.size();++i){
            const auto& op=plan_[i];
            const auto& station=draft_.stations.at(op.setup);
            const auto& punch=station.punches.front();
            const auto& die=station.dies.front();
            QStringList row{QString::number(i+1),bend_name(strip().index(op.bend)),op.reversed?tr("Reverse direction"):"—",
                tooling_name(int(op.setup)),tool_name(upper_,punch),
                punch.source.starts_with("body:")?"—":layout_text(*stock::read(station.punches),station_span(station)),mm(station.nose_mm),
                tool_name(lower_,die)+(die.source.starts_with("body:")?"":" · "+mm(die.length_mm)),
                mm(station.support_span_mm),mm(station.shoulder_mm),mm(station.lift_mm)};
            if(prototype())row<<mm(stops_[i].x)<<mm(stops_[i].y)<<mm(stops_[i].offset_z);
            if(show_exit)row<<exit_name(op.withdrawal);
            rows<<row.join('\t');
        }
        return rows.join('\n');
    }
    void select_station(int i){
        if(i<0)return;
        filling_=true;
        const auto& s=draft_.stations.at(i);
        for(auto* box:{upper_,lower_}){
            const auto& ref=box==upper_?s.punches[0].source:s.dies[0].source;
            box->clear();
            if(box==upper_){
                box->addItem(tr("Straight 78° · 12 mm"),"slim-punch");
                box->addItem(tr("Full wedge 80°"),"ideal-punch");
                box->addItem(tr("Gooseneck 78° · 18 mm offset"),"gooseneck-78");
                const auto deep=tr("Deep gooseneck %1° · R3 · H%2 · %3 mm throat");
                box->addItem(deep.arg(80).arg(163).arg(21),"deep-80-r3-h163");
                box->addItem(deep.arg(85).arg(250).arg(22),"deep-85-r3-h250");
            }else{
                box->addItem(tr("V 78° · H 90 mm"),"die-78");
                box->addItem(tr("V 80°"),"ideal-die");
            }
            for(const auto& item:solids_)if(item.id!=draft_.body_id&&(!prototype()||ref=="body:"+item.id))
                box->addItem(item.name,QString::fromStdString("body:"+item.id));
            box->setCurrentIndex(box->findData(QString::fromStdString(ref)));
            box->setPlaceholderText(tr("Missing tool body"));
        }
        span_->setValue(s.support_span_mm);shoulder_->setValue(s.shoulder_mm);
        nose_->setValue(s.nose_mm);lift_->setValue(s.lift_mm);
        show_layout(s);
        remove_->setEnabled(draft_.stations.size()>1);
        filling_=false;
    }
    void station_list(int at){
        const QSignalBlocker block(station_);
        station_->clear();
        for(int j=0;j<int(draft_.stations.size());++j)station_->addItem(tooling_name(j));
        station_->setCurrentIndex(at);select_station(at);populate_order();
    }
    void update_note(){
        show_frame_->setText(prototype()?tr("Backgauge"):tr("Fixed press frame"));
        if(body_->currentIndex()>=0&&!strip().returns.empty()){
            note_->setText(tr("Returns first, then plain walls, then walls with returns. The sheet stays rigid. Press frame, force and springback are not checked."));
            return;
        }
        if(prototype()){
            note_->setText(tr("1000 mm die. [ ] marks a punch gap. Automatic backgauge spacing. Frame, force and forming across gaps are not checked."));
            return;
        }
        note_->setText(body_->currentIndex()>=0&&strip().four_wall_box?
            tr("Boxes require built-in tools without a frame. Force and springback are not calculated."):
            tr("Only selected geometry is checked. Force and springback are not calculated."));
    }
    Station new_station(double span){
        auto s=standard_station(span);
        if(strip().converted){
            s.support_span_mm=std::max(16.,8.*strip().gauge_mm);
            s.nose_mm=strip().bands[1].inside_mm;
            for(std::size_t n=2;n<9;n+=2){
                double height=strip().bands[n].developed_mm+strip().bands[1].inside_mm+strip().gauge_mm;
                if(const auto j=strip().return_bend(n-1)){
                    height+=strip().bands[j].inside_mm+strip().gauge_mm;
                    if(std::abs(span-strip().punch_span(j))<1.e-7){
                        s.nose_mm=strip().bands[j].inside_mm;
                        // Initial opening for a short lip. The continuous
                        // support test still has to verify both shoulders.
                        s.support_span_mm=std::min(s.support_span_mm,16.);
                    }
                }
                s.lift_mm=std::max(s.lift_mm,1.6*height);
            }
        }
        target_spans_[s.id]=span;
        stock::fit(s,span,prototype());
        return s;
    }
    void source_changed(){
        invalidate();target_spans_.clear();
        if(body_->currentIndex()>=0&&strip().converted&&draft_.stations.empty())draft_.machine=pb::prototype_id;
        update_note();
        run_->setEnabled(body_->currentIndex()>=0);
        if(body_->currentIndex()<0){
            report("Select a Sheet Profile or a four-wall box. Rectangular boxes made with Sheet from Body are supported.");
            populate_order();return;
        }
        draft_.body_id=strip().body_id;
        machine_->clear();machine_->addItem(tr("Tools only"),QString());
        machine_->addItem(tr("Prototype 1000"),pb::prototype_id);
        for(const auto& item:solids_)if(item.id!=draft_.body_id)
            machine_->addItem(item.name,QString::fromStdString("body:"+item.id));
        machine_->setCurrentIndex(draft_.machine.empty()?0:machine_->findData(QString::fromStdString(draft_.machine)));
        machine_->setPlaceholderText(tr("Missing machine body"));
        for(auto& station:draft_.stations){
            const auto span=station_span(station);
            target_spans_[station.id]=span;
            stock::fit(station,span,prototype());
        }
        std::vector<document::BrakeStep> order;
        for(const auto& b:strip().bands)if(b.turn_rad!=0.){
            const auto span=strip().punch_span(strip().index(b.id));
            auto match=std::ranges::find_if(draft_.stations,[&](const auto& s){
                return !strip().converted||std::abs(setup(s).punch_length_mm-span)<1.e-7;
            });
            if(match==draft_.stations.end()){
                draft_.stations.push_back(new_station(span));
                match=std::prev(draft_.stations.end());
            }
            order.push_back({b.id,match->id});
        }
        const auto sorted=[](const auto& rows){
            std::vector<std::string> ids;
            for(const auto& row:rows)ids.push_back(row.bend_id);
            std::ranges::sort(ids);return ids;
        };
        if(!strip().returns.empty())std::stable_sort(order.begin(),order.end(),[&](const auto& a,const auto& b){
            return strip().forming_group(strip().index(a.bend_id))<strip().forming_group(strip().index(b.bend_id));
        });
        if(sorted(order)!=sorted(draft_.order))draft_.order=std::move(order);
        station_list(0);
    }
    void calculate(){
        if(work_){invalidate();return;}
        invalidate();
        if(prototype()&&std::ranges::any_of(draft_.stations,[](const auto& s){
            return s.punches.front().source.starts_with("body:")||s.dies.front().source.starts_with("body:");
        })){
            report("Select built-in tools for Prototype 1000.");return;
        }
        double shortest=strip().width_mm,longest=shortest;
        if(strip().converted)for(std::size_t n=1;n<strip().bands.size();n+=2){
            shortest=std::min(shortest,strip().punch_span(n));
            longest=std::max(longest,strip().punch_span(n));
        }
        if(prototype()&&longest>pb::prototype_width_mm){
            report("Bend length exceeds 1000 mm.");return;
        }
        if(prototype()&&pb::prototype_gauge.pitch(shortest)<=0.){
            report("The bend is too short for both backgauge stops.");return;
        }
        for(const auto& s:draft_.stations)if(stock::segmented(s.punches)&&
            std::abs(stock::read(s.punches)->span()-station_span(s))>1.e-7){
            report("Match the punch span including the gap to the bend length.");return;
        }
        if(strip().four_wall_box&&((!draft_.machine.empty()&&!prototype())||std::ranges::any_of(draft_.stations,[](const auto& s){
            return s.punches.front().source.starts_with("body:")||s.dies.front().source.starts_with("body:");
        }))){
            report("Boxes require built-in tools without a frame. Force and springback are not calculated.");
            return;
        }
        pb::Search options;
        for(const auto& s:draft_.stations)options.setups.push_back(setup(s));
        for(const auto& step:draft_.order){
            const auto it=std::ranges::find(draft_.stations,step.station_id,&Station::id);
            if(it==draft_.stations.end())return;
            options.locked.emplace_back();
            if(step.locked)options.locked.back()=pb::Operation{step.bend_id,std::size_t(it-draft_.stations.begin()),step.reverse};
        }
        auto task=work_=std::make_shared<Work>();
        calculation_.start();show_progress();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        report("Checking bend order and withdrawal…");
        run_->setText(tr("Stop"));
        // No live document, viewer or dialog pointers cross the worker boundary.
        QThreadPool::globalInstance()->start([task,part=strip(),options,gap=draft_.clearance_mm,
                                              stations=draft_.stations,solids=solids_,machine=draft_.machine]()mutable{
            try{
                options.deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
                pb::Limits limits;
                limits.gap_mm=gap;
                limits.stop=[&]{return task->stop.load()||std::chrono::steady_clock::now()>=options.deadline;};
                std::vector<pb::Tooling> tools;
                for(std::size_t i=0;i<stations.size();++i)
                    tools.push_back(tooling(options.setups[i],stations[i],solids,part,machine));
                if(machine==pb::prototype_id&&std::ranges::all_of(tools,[](const auto& t){
                    return !t.punch&&!t.die&&t.ram.empty()&&t.bed.empty();
                }))options.forward_workers=std::max(1,QThread::idealThreadCount()-1);
                task->plan=pb::solve(part,options,[&](const auto& state,const pb::Operation& op,bool forward){
                    if(task->stop){
                        if(!forward)options.deadline=std::chrono::steady_clock::time_point::min();
                        return pb::Trial{};
                    }
                    const auto& s=options.setups[op.setup];
                    task->forward=forward;
                    if(!forward)++task->trials;
                    auto result=pb::verify_stroke(part,state,op,s,tools[op.setup],limits,forward);
                    if(forward)++task->checked;
                    return result;
                });
                task->preparing=true;
                const auto prepare=[&](const pb::Operation& op){
                    if(!task->stop&&!task->meshes.contains(op.setup))
                        task->meshes.emplace(op.setup,pb::preview_tooling(part,options.setups[op.setup],tools[op.setup]));
                };
                for(const auto& op:task->plan.operations)prepare(op);
                if(task->plan.obstruction)prepare(task->plan.obstruction->operation);
            }catch(...){task->plan={};}
            task->done=true;
        });
        poll_.start(60);
    }
    void collect(){
        if(!work_)return;
        if(!work_->done){show_progress();return;}
        bubble_->hide();
        auto task=std::move(work_);poll_.stop();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(true);run_->setText(tr("Calculate"));
        const auto& result=task->plan;
        if(result.operations.empty()){
            if(result.obstruction){
                obstruction_=result.obstruction;
                result_=task;
                display_obstruction(true);
            }
            report(result.status==pb::Status::Infeasible?"No feasible sequence with these tools and locks.":
                              "Verification incomplete. No sequence confirmed.");
            return;
        }
        saved_.reset();shown_.reset();
        if(prepared){
            prepared(std::move(task));
            accept();
            return;
        }
        result_=task;plan_=result.operations;
        for(std::size_t i=0;i<plan_.size();++i){
            const auto& op=plan_[i];
            draft_.order[i]={op.bend,draft_.stations[op.setup].id,op.reversed,draft_.order[i].locked};
        }
        populate_order();
        if(prototype()){
            auto state=strip().fractions(false);
            for(const auto& op:plan_){
                stops_.push_back(pb::locate_backgauge(strip(),state,op,setup(draft_.stations.at(op.setup))));
                state[strip().index(op.bend)]=1.;
            }
        }
        if(uses_shift())report("Sheet motion during retraction and withdrawal checked. Free space outside the tools is assumed.");
        else if(uses_tilt())report("Stroke and tilted withdrawal checked. Free space outside the tools is assumed.");
        else if(prototype())report("Front loading, forming against the stops and front removal checked. Free space outside the tools is assumed.");
        else report("Stroke and axial withdrawal checked. Free space outside the tools is assumed.");
        transport(true);show_frame(0.,true);
    }
    void display_obstruction(bool fit){
        const auto& op=obstruction_->operation;
        const auto& contact=obstruction_->contact;
        const auto& mesh=result_->meshes.at(op.setup);
        auto pose=pb::stroke(strip(),obstruction_->before,op,setup(draft_.stations.at(op.setup)),
                             contact.phase,contact.fraction);
        place_axially(pose,mesh,contact.phase);
        auto frame=scene(strip(),pose,mesh,op.bend,visibility(),&contact);
        if(prototype()&&show_frame_->isChecked()){
            const auto stops=pb::locate_backgauge(strip(),obstruction_->before,op,setup(draft_.stations.at(op.setup)));
            draw_gauge(frame,stops,stops.position(contact.phase,contact.fraction));
        }
        view_->set_mesh(std::move(frame),fit);
        view_->set_transient_points({contact.location});
        if(fit)orient();
        show_obstruction();
    }
    void place_axially(pb::Placement& p,const pb::ToolMeshes& mesh,pb::Phase phase)const{
        if(prototype()||strip().four_wall_box||(phase!=pb::Phase::Insert&&phase!=pb::Phase::Withdraw))return;
        const double nominal=1.05*strip().width_mm;
        const double length=std::max(nominal,strip().width_mm*.55-mesh.minimum_z+draft_.clearance_mm);
        for(auto& row:p.stations)row.start.origin.z*=length/nominal;
    }
    QString phase_name(pb::Phase phase)const{
        switch(phase){
        case pb::Phase::Insert:return prototype()?tr("Front loading"):tr("Axial feed");
        case pb::Phase::Approach:return tr("Approach");
        case pb::Phase::Bend:return tr("Forming");
        case pb::Phase::Retract:return prototype()?tr("Ram and backgauge return"):tr("Retract");
        case pb::Phase::Withdraw:return prototype()?tr("Front removal"):tr("Withdrawal");
        }
        return {};
    }
    void show_obstruction(){
        const auto& op=obstruction_->operation;
        const auto& contact=obstruction_->contact;
        const auto& s=draft_.stations.at(op.setup);
        auto label=[&](const std::string& id){
            if(id=="gauge")return tr("Backgauge");
            if(auto it=std::ranges::find(s.punches,id,&document::BrakeTool::id);it!=s.punches.end())
                return tr("Punch")+" "+QString::number(1+(it-s.punches.begin()));
            if(id==s.dies.front().id)return tr("V die");
            if(auto it=std::ranges::find(solids_,id,&ToolSource::id);it!=solids_.end())return it->name;
            return tr("Sheet region %1").arg(strip().index(id)+1);
        };
        phase_->setText(tr("Rejected trial at bend %1 · %2 · %3 · %4° · %5 / %6")
            .arg(strip().index(op.bend)/2+1).arg(tooling_name(static_cast<int>(op.setup)),
                 phase_name(contact.phase),locale().toString(std::abs(contact.turn_rad)*180./std::numbers::pi,'f',1),
                 label(contact.first),label(contact.second)));
    }
    void frame_sequence(){
        // Frame the complete playback once. Only presentation bounds are
        // sampled here, never collision geometry or stored CAD references.
        std::vector<kernel::Vec3> points;
        auto state=strip().fractions(false);
        for(const auto& op:plan_){
            const auto s=setup(draft_.stations.at(op.setup));
            const auto& mesh=result_->meshes.at(op.setup);
            if(prototype()){
                const auto& g=stops_.at(&op-plan_.data());
                for(double x:{g.x,g.park_x})for(const auto& block:g.blocks(x))
                    for(double u:{block.low.x,block.high.x})for(double v:{block.low.y,block.high.y})
                        for(double w:{block.low.z,block.high.z})points.push_back({u,v,w});
            }
            points.insert(points.end(),mesh.bed.vertices.begin(),mesh.bed.vertices.end());
            points.insert(points.end(),mesh.frame.vertices.begin(),mesh.frame.vertices.end());
            for(auto q:mesh.ram.vertices){q.y+=s.lift_mm+strip().gauge_mm;points.push_back(q);}
            for(int step=0;step<=8;++step){
                const auto p=pb::stroke(strip(),state,op,s,pb::Phase::Bend,step/8.);
                for(std::size_t n=0;n<p.stations.size();++n)for(double u:{0.,.5,1.}){
                    const double width=p.width(strip(),n,u);
                    for(double z:{-.5,.5}){
                        auto q=p.point(n,u,0.,width*z);
                        points.push_back(q);
                        if(!prototype()&&strip().four_wall_box&&(step==0||step==8)){
                            q.z-=p.travel_mm;
                            points.push_back(q);
                        }
                    }
                }
            }
            if(prototype()||op.withdrawal.tilt_rad>0.||op.withdrawal.shift_mm>0.)
            for(const auto phase:{pb::Phase::Insert,pb::Phase::Retract,pb::Phase::Withdraw})
            for(double t:{0.,.25,.5,.75,1.}){
                if(phase==pb::Phase::Insert&&(!prototype()||t!=0.))continue;
                const auto p=pb::stroke(strip(),state,op,s,phase,t);
                for(std::size_t n=0;n<p.stations.size();++n)for(double u:{0.,1.})for(double z:{-.5,.5})
                    points.push_back(p.point(n,u,0.,z*p.width(strip(),n,u)));
            }
            state[strip().index(op.bend)]=1.;
        }
        auto low=points.front(),high=low;
        for(const auto& q:points){
            low.x=std::min(low.x,q.x);low.y=std::min(low.y,q.y);low.z=std::min(low.z,q.z);
            high.x=std::max(high.x,q.x);high.y=std::max(high.y,q.y);high.z=std::max(high.z,q.z);
        }

        const double x=(low.x+high.x)*.5,y=(low.y+high.y)*.5,z=(low.z+high.z)*.5;
        const double aspect=double(view_->width())/std::max(1,view_->height());
        if(strip().four_wall_box){
            // Keep the entire transfer in the same fixed camera.
            const auto rotation=initial_rotation();
            QVector3D lo(1.e20f,1.e20f,1.e20f),hi=-lo;
            for(const auto& q:points){
                const auto r=rotation.rotatedVector(QVector3D(q.x,q.y,q.z));
                for(int k=0;k<3;++k){lo[k]=std::min(lo[k],r[k]);hi[k]=std::max(hi[k],r[k]);}
            }
            const auto centre=rotation.conjugated().rotatedVector(.5f*(lo+hi));
            const double radius=.5*std::max((hi.x()-lo.x())/std::max(1.,aspect),
                                           (hi.y()-lo.y())*std::min(1.,aspect));
            view_->fit_points({{centre.x(),centre.y()-radius,centre.z()},{centre.x(),centre.y()+radius,centre.z()}});
            orient();return;
        }
        const double span=std::max({(high.x-low.x)/std::max(1.,aspect),high.y-low.y,high.z-low.z});
        view_->fit_points({{x,y-.5*span,z},{x,y+.5*span,z}});
        orient();
    }
    QQuaternion initial_rotation()const{
        return QQuaternion::fromAxisAndAngle(1,0,0,strip().four_wall_box?22.F:10.F)*
               QQuaternion::fromAxisAndAngle(0,1,0,prototype()?35.F:strip().four_wall_box?-35.F:-18.F);
    }
    void orient(){
        // Machine Y is vertical. Set the initial orientation synchronously,
        // keeping subsequent user navigation intact while scrubbing.
        auto camera=view_->camera_state();
        const auto rotation=initial_rotation();
        camera[0]=rotation.scalar();camera[1]=rotation.x();
        camera[2]=rotation.y();camera[3]=rotation.z();
        view_->set_camera_state(camera);
    }
    void show_frame(double cursor,bool fit=false){
        if(plan_.empty())return;
        cursor_=std::clamp(cursor,0.,1.);
        const auto pos=cursor_*plan_.size();
        const auto i=std::min(static_cast<std::size_t>(pos),plan_.size()-1);
        const auto local=pos-i;
        const auto section=std::min(4,static_cast<int>(local*5.));
        static constexpr auto phases=std::array{pb::Phase::Insert,pb::Phase::Approach,pb::Phase::Bend,pb::Phase::Retract,pb::Phase::Withdraw};
        const auto cycle=prototype()?pb::prototype_cycle(local):pb::CyclePose{phases[section],local*5.-section};
        auto state=strip().fractions(false);
        for(std::size_t n=0;n<i;++n)state[strip().index(plan_[n].bend)]=1.;
        const auto& op=plan_[i];
        const auto s=setup(draft_.stations.at(op.setup));
        try{
            const auto p=pb::stroke(strip(),state,op,s,cycle.phase,std::clamp(cycle.fraction,0.,1.));
            auto placed=p;
            const auto& mesh=result_->meshes.at(op.setup);
            place_axially(placed,mesh,cycle.phase);
            auto frame=scene(strip(),placed,mesh,op.bend,visibility());
            if(prototype()&&show_frame_->isChecked()){
                const auto& gauge=stops_.at(i);
                draw_gauge(frame,gauge,gauge.position(local));
            }
            view_->set_mesh(std::move(frame),false);
            if(fit)frame_sequence();
            const auto angle=std::abs(p.stations[strip().index(op.bend)].turn)*180./std::numbers::pi;
            const auto withdrawing=cycle.phase==pb::Phase::Withdraw&&
                (op.withdrawal.tilt_rad>0.||op.withdrawal.shift_mm>0.);
            phase_->setText(QString("%1 / %2   ·   %3   ·   %4°   ·   %5").arg(i+1).arg(plan_.size())
                .arg(cycle.positioning?tr("Positioning backgauge"):withdrawing?exit_name(op.withdrawal):phase_name(cycle.phase),locale().toString(angle,'f',1),tooling_name(int(op.setup))));
            if(prototype())phase_->setText(phase_->text()+" · X "+mm(stops_[i].position(local))+" · Y "+mm(stops_[i].y));
        }catch(...){invalidate();report("Invalid press brake setup.");return;}
        if(cursor_>=1.)tick_.stop();
        if(order_->currentRow()!=int(i))order_->setCurrentCell(int(i),0);
        prev_->setEnabled(cursor_>0.);next_->setEnabled(cursor_<1.);
        show_playback(tick_.isActive(),cursor_,5.*plan_.size());
    }
    void retranslate(){
        set_internal_title(tr("Press brake"));
        for(const auto& [label,key]:labels_)label->setText(tr(key));
        order_->setHorizontalHeaderLabels({tr("Bend angle"),tr("Tool"),tr("Reverse direction"),tr("Lock step")});
        upper_->setToolTip(tr("XY section. Punch tip at the origin, body towards +Y. Centre the length on Z = 0."));
        lower_->setToolTip(tr("XY section. Origin on the V centreline at the shoulder tops, body towards −Y. Centre the length on Z = 0."));
        single_->setText(tr("One bend"));
        copy_->setText(tr("Copy sequence"));
        machine_->setToolTip(tr("3D body in mm. Z follows the bend. Center the working profile at X = 0, Y = 0 and the width at Z = 0."));
        update_note();
        add_->setText(tr("Přidat"));remove_->setText(tr("Odstranit"));
        prev_->setText(tr("Previous bend"));next_->setText(tr("Next bend"));
        speed_->setToolTip(tr("Playback speed"));speed_->setAccessibleName(tr("Playback speed"));
        show_punch_->setText(tr("Punch"));show_die_->setText(tr("V die"));
        run_->setText(work_?tr("Stop"):tr("Calculate"));
        play_->setText(tr("Start playback"));pause_->setText(tr("Pause playback"));stop_->setText(tr("Stop playback"));
    }
    void changeEvent(QEvent* e)override{
        PropertiesSubWindow::changeEvent(e);
        if(e->type()==QEvent::LanguageChange&&note_){
            retranslate();station_list(station_->currentIndex());
            if(machine_->count()){
                machine_->setItemText(0,tr("Tools only"));machine_->setItemText(1,tr("Prototype 1000"));
            }
            machine_->setPlaceholderText(tr("Missing machine body"));
            if(status_key_)report(status_key_);
            if(obstruction_)show_obstruction();
            else if(!plan_.empty()){show_frame(cursor_);copy_->setToolTip(sequence());}
        }
    }
    bool submit()override{
        if(playback_only_)return true;
        if(work_||body_->currentIndex()<0)return false;
        auto submitted=saved_&&shown_&&*shown_==draft_?*saved_:draft_;
        submitted.name=name_->text().trimmed().toStdString();
        if(submitted.name.empty()||!commit_(submitted)){
            show_submission_error(tr("Invalid press brake study."));return false;
        }
        return true;
    }
public:
    std::function<void(std::shared_ptr<Work>)> prepared;
    void play_result(std::shared_ptr<Work> task){
        work_=std::move(task);
        collect();
    }
    void prepare_result(){
        if(run_->isEnabled())QTimer::singleShot(0,run_,&QPushButton::click);
    }
    ~BrakeDialog()override{if(work_)work_->stop=true;}
    BrakeDialog(Study draft,std::vector<Source> sources,std::vector<ToolSource> solids,std::function<bool(const Study&)> commit,QWidget* parent,bool playback)
        :PropertiesSubWindow(tr("Press brake"),parent),draft_(std::move(draft)),sources_(std::move(sources)),solids_(std::move(solids)),commit_(std::move(commit)){
        setObjectName("pressBrakeDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* area=new QHBoxLayout;content_layout()->addLayout(area,1);
        auto* setup=new QWidget(this);
        auto* left=new QVBoxLayout(setup);left->setContentsMargins(0,0,0,0);
        area->addWidget(setup);
        auto* form=new QFormLayout;left->addLayout(form);
        auto field=[&](const char* text,QWidget* control){
            auto* label=new QLabel(this);labels_.emplace_back(label,text);
            form->addRow(label,control);
        };
        name_=new QLineEdit(QString::fromStdString(draft_.name),this);field("Název",name_);
        body_=new QComboBox(this);body_->setObjectName("brakeSource");field("Těleso",body_);
        for(const auto& item:sources_)body_->addItem(item.name,QString::fromStdString(item.strip.body_id));
        body_->setCurrentIndex(body_->findData(QString::fromStdString(draft_.body_id)));
        machine_=new QComboBox(this);machine_->setObjectName("brakeFrame");field("Machine",machine_);
        connect(machine_,&QComboBox::activated,this,[this]{
            if(body_->currentIndex()<0)return;
            draft_.machine=machine_->currentData().toString().toStdString();
            for(auto& s:draft_.stations)stock::fit(s,station_span(s),prototype());
            invalidate();select_station(station_->currentIndex());update_note();
        });
        auto* row=new QHBoxLayout;left->addLayout(row);
        station_=new QComboBox(this);station_->setObjectName("brakeStation");row->addWidget(station_,1);
        add_=new QPushButton(this);remove_=new QPushButton(this);
        row->addWidget(add_);row->addWidget(remove_);
        form=new QFormLayout;left->addLayout(form);
        upper_=new QComboBox(this);upper_->setObjectName("brakePunch");field("Punch",upper_);
        lower_=new QComboBox(this);lower_->setObjectName("brakeDie");field("V die",lower_);
        for(auto* box:{upper_,lower_}){
            connect(box,&QComboBox::activated,this,[this,box]{
                if(filling_||station_->currentIndex()<0)return;
                auto& s=draft_.stations.at(station_->currentIndex());
                const auto ref=box->currentData().toString().toStdString();
                if(box==upper_&&s.punches.front().source!=ref)stock::arrange(s.punches,{},station_span(s));
                (box==upper_?s.punches.front():s.dies.front()).source=ref;
                if(box==upper_&&deep_punch(ref)!=pb::DeepPunch::None){
                    const QSignalBlocker block(nose_);
                    s.nose_mm=3.;nose_->setValue(s.nose_mm);
                }
                stock::fit(s,station_span(s),prototype());invalidate();show_layout(s);
            });
        }
        auto number=[&](const char* label,const char* key,double minimum){
            auto* box=new QDoubleSpinBox(this);box->setObjectName(key);box->setDecimals(4);box->setRange(minimum,10000.);box->setSuffix(" mm");
            box->setKeyboardTracking(false);field(label,box);return box;
        };
        segments_=new QComboBox(this);segments_->setObjectName("brakeSegments");
        segments_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        segments_->setMinimumContentsLength(22);field("Punch segments",segments_);
        space_=number("Segment gap","brakeSpace",0.);
        connect(segments_,&QComboBox::activated,this,[this](int n){change_layout(segments_->itemData(n).toInt());});
        connect(space_,&QDoubleSpinBox::valueChanged,this,[this]{change_layout(-4);});
        span_=number("Shoulder spacing","brakeSpan",.01);
        shoulder_=number("Shoulder radius","brakeShoulder",0.);
        nose_=number("Punch radius","brakeNose",0.);
        lift_=number("Ram lift","brakeLift",.01);
        gap_=number("Minimum clearance","brakeGap",.0001);
        gap_->setValue(draft_.clearance_mm);
        const auto bind=[&](QDoubleSpinBox* box,double Station::*member){
            connect(box,&QDoubleSpinBox::valueChanged,this,[this,member](double v){
                if(filling_||station_->currentIndex()<0)return;
                draft_.stations.at(station_->currentIndex()).*member=v;invalidate();
            });
        };
        bind(span_,&Station::support_span_mm);bind(shoulder_,&Station::shoulder_mm);
        bind(nose_,&Station::nose_mm);bind(lift_,&Station::lift_mm);
        connect(gap_,&QDoubleSpinBox::valueChanged,this,[this](double v){draft_.clearance_mm=v;invalidate();});
        connect(station_,&QComboBox::currentIndexChanged,this,&BrakeDialog::select_station);
        connect(add_,&QPushButton::clicked,this,[this]{
            if(body_->currentIndex()<0)return;
            invalidate();
            auto span=strip().punch_span(1);
            if(strip().converted){
                span=station_span(draft_.stations.at(station_->currentIndex()));
                for(std::size_t n=1;n<strip().bands.size();n+=2)if(std::ranges::none_of(draft_.stations,[&](const auto& s){
                    return std::abs(station_span(s)-strip().punch_span(n))<1.e-7;
                })){span=strip().punch_span(n);break;}
            }
            draft_.stations.push_back(new_station(span));
            station_list(int(draft_.stations.size())-1);
        });
        connect(remove_,&QPushButton::clicked,this,[this]{
            const int i=station_->currentIndex();
            if(i<0||draft_.stations.size()<2)return;
            invalidate();const auto id=draft_.stations[i].id;
            target_spans_.erase(id);
            draft_.stations.erase(draft_.stations.begin()+i);
            for(auto& step:draft_.order)if(step.station_id==id){step.station_id=draft_.stations.front().id;step.locked=false;}
            station_list(0);
        });
        order_=new QTableWidget(0,4,this);order_->setObjectName("brakeOrder");
        order_->setMinimumSize(420,122);order_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        order_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);left->addWidget(order_,1);
        run_=new QPushButton(this);run_->setObjectName("brakeCalculate");left->addWidget(run_);
        auto* right=new QVBoxLayout;area->addLayout(right,1);
        view_=new viewer::MeshView(this);view_->setObjectName("brakeView");view_->setMinimumSize(320,270);
        view_->set_selection_contract({});view_->set_display_mode(viewer::DisplayMode::Shaded);
        view_->set_body_surface_styles(kernel::SurfaceStyle{"#45BCD7"},{},
            {{"\x1f" "ram",kernel::SurfaceStyle{"#F4AB50"}},{"\x1f" "bed",kernel::SurfaceStyle{"#8899B1"}},
             {"\x1f" "gauge",kernel::SurfaceStyle{"#45DDAC"}},{"\x1f" "frame",kernel::SurfaceStyle{"#97A792"}},{"\x1f" "bend",kernel::SurfaceStyle{"#A5F45D"}},
             {"\x1f" "collision",kernel::SurfaceStyle{"#F24846"}}});
        right->addWidget(view_,1);
        bubble_=new ui::OperationBubble(view_);
        bubble_->setObjectName("brakeProgress");
        bubble_->setAttribute(Qt::WA_TransparentForMouseEvents);
        progress_=new QLabel(bubble_);
        progress_->setTextFormat(Qt::PlainText);
        progress_->setAlignment(Qt::AlignCenter);
        bubble_->row->addWidget(progress_);
        bubble_->hide();
        phase_=new QLabel(this);phase_->setTextFormat(Qt::PlainText);phase_->setWordWrap(true);phase_->setObjectName("brakePhase");right->addWidget(phase_);
        auto* display=new QHBoxLayout;right->addLayout(display);
        const auto toggle=[&](const char* name){
            auto* control=new QCheckBox(this);control->setObjectName(name);control->setChecked(true);
            display->addWidget(control);
            connect(control,&QCheckBox::toggled,this,[this]{
                if(obstruction_)display_obstruction(false);
                else if(!plan_.empty()){show_frame(cursor_);copy_->setToolTip(sequence());}
            });
            return control;
        };
        show_punch_=toggle("brakeShowPunch");show_die_=toggle("brakeShowDie");show_frame_=toggle("brakeShowFrame");
        display->addStretch();
        speed_=new QComboBox(this);speed_->setObjectName("brakeSpeed");
        for(double factor:{.25,.5,1.,2.,4.})speed_->addItem(locale().toString(factor,'g',3)+"×",factor);
        speed_->setCurrentIndex(2);display->addWidget(speed_);
        connect(speed_,&QComboBox::currentIndexChanged,this,[this]{
            if(tick_.isActive()){from_=cursor_;clock_.restart();}
        });
        auto* steps=new QHBoxLayout;right->addLayout(steps);
        prev_=new QPushButton(this);next_=new QPushButton(this);
        prev_->setObjectName("brakePrevious");next_->setObjectName("brakeNext");
        steps->addWidget(prev_);steps->addWidget(next_);
        single_=new QCheckBox(this);single_->setObjectName("brakeSingle");steps->addWidget(single_);
        copy_=new QPushButton(this);copy_->setObjectName("brakeCopy");steps->addWidget(copy_);
        connect(copy_,&QPushButton::clicked,this,[this]{QGuiApplication::clipboard()->setText(sequence());});
        connect(single_,&QCheckBox::toggled,this,[this]{tick_.stop();});
        connect(order_->verticalHeader(),&QHeaderView::sectionClicked,this,[this](int n){
            if(plan_.empty()||n<0||std::size_t(n)>=plan_.size())return;
            tick_.stop();show_frame(double(n)/plan_.size());
        });
        add_playback(this,right,"brake",true);
        message_=new QLabel(this);message_->setWordWrap(true);message_->setObjectName("brakeStatus");
        content_layout()->addWidget(message_);
        note_=new QLabel(this);note_->setWordWrap(true);content_layout()->addWidget(note_);
        connect(run_,&QPushButton::clicked,this,&BrakeDialog::calculate);
        connect(&poll_,&QTimer::timeout,this,&BrakeDialog::collect);
        connect(body_,&QComboBox::currentIndexChanged,this,&BrakeDialog::source_changed);
        connect(play_,&QAction::triggered,this,[this]{
            if(plan_.empty())return;
            from_=cursor_>=1.?0.:cursor_;until_=1.;
            if(single_->isChecked()){
                const auto index=std::clamp(order_->currentRow(),0,int(plan_.size())-1);
                from_=double(index)/plan_.size();until_=double(index+1)/plan_.size();
            }
            clock_.start();tick_.start(33);show_frame(from_);
        });
        connect(&tick_,&QTimer::timeout,this,[this]{
            if(plan_.empty())return;
            const auto time=from_+clock_.elapsed()*speed_->currentData().toDouble()/(5000.*plan_.size());
            if(time>=until_)tick_.stop();
            show_frame(std::min(time,until_<1.?until_-1.e-8/plan_.size():1.));
        });
        connect(pause_,&QAction::triggered,this,[this]{tick_.stop();show_frame(cursor_);});
        connect(stop_,&QAction::triggered,this,[this]{tick_.stop();show_frame(0.);});
        connect(timeline_,&QSlider::valueChanged,this,[this](int value){tick_.stop();show_frame(value/1000.);});
        connect(prev_,&QPushButton::clicked,this,[this]{
            tick_.stop();if(!plan_.empty())show_frame((std::ceil(cursor_*plan_.size()-1.e-9)-1.)/plan_.size());
        });
        connect(next_,&QPushButton::clicked,this,[this]{
            tick_.stop();if(!plan_.empty())show_frame((std::floor(cursor_*plan_.size()+1.e-9)+1.)/plan_.size());
        });
        retranslate();
        const auto initial=draft_;
        source_changed();
        if(!initial.stations.empty()&&initial!=draft_){
            saved_=initial;shown_=draft_;
            report("The profile changed. Review the bend order and calculate again.");
        }
        playback_only_=playback;
        if(playback){
            setup->hide();
            auto* machine=new QLabel(name_->text()+" · "+machine_->currentText(),this);
            machine->setTextFormat(Qt::PlainText);machine->setObjectName("brakeAssignedMachine");
            right->insertWidget(0,machine);
        }
        set_initial_size({1040,650});
    }
};
}
struct BrakePlayback {
    std::shared_ptr<Work> result;
    std::function<bool()> current;
};

bool PrintWorkspace::brake_ready(Window& w){
    const auto& state=w.print_workspace_;
    return active_brake(w)&&state->brake_playback_&&state->brake_playback_->current();
}

void AssemblyWorkspaceWindow::show_press_brake(const std::string& id,bool remove,bool playback){
    const auto owner=workspace_.active_document_id();
    if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty()||
       owner!=workspace_.displayed_document_id())return;
    auto* part=workspace_.open_part(owner);if(!part||workspace_.part_read_only(owner))return;
    const auto& doc=part->session.document();
    const auto& rows=doc.brake_studies;
    auto found=std::ranges::find(rows,id,&Study::id);
    if(!id.empty()&&found==rows.end())return;
    if(remove){
        if(found==rows.end())return;
        auto next=doc;
        next.brake_studies.erase(next.brake_studies.begin()+(found-rows.begin()));
        workspace::commit_part_document_metadata(workspace_,owner,std::move(next));
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();return;
    }
    std::vector<Source> sources;
    std::vector<ToolSource> solids;
    for(const auto& key:doc.body_history.order()){
        const auto* body=doc.body_history.find(key);
        if(!body||body->suppressed||body->cursor!=body->entries.size())continue;
        try{
            const auto* shape=workspace::calculated_material_source(part->session,key);
            if(!shape)continue;
            solids.push_back({key,QString::fromStdString(body->name),*shape});
            if(auto strip=workspace::brake_profile(doc,key))
                sources.push_back({QString::fromStdString(body->name),std::move(*strip)});
        }catch(const std::exception&){continue;}
    }
    Study initial;
    if(found!=rows.end())initial=*found;
    else {
        initial.id=kernel::make_stable_id();
        int n=0;
        do{
            initial.name=(tr("Press brake")+" "+QString::number(++n).rightJustified(2,'0')).toStdString();
        }while(std::ranges::find(rows,initial.name,&Study::name)!=rows.end());
        initial.clearance_mm=.05;
        for(const auto& source:sources)
            if(initial.body_id.empty()||source.strip.body_id==doc.body_history.active_body_id())initial.body_id=source.strip.body_id;
    }
    const auto revision=part->session.revision();
    const auto identity=part->runtime_identity;
    const bool editable=(initial.machine.empty()||initial.machine==pb::prototype_id||initial.machine.starts_with("body:"))&&std::ranges::all_of(initial.stations,supported);
    if(!editable)sources.clear();
    auto* dialog=new BrakeDialog(std::move(initial),std::move(sources),std::move(solids),
        [this,owner,revision,identity](const Study& study){
            auto* state=workspace_.open_part(owner);
            if(!state||workspace_.active_document_id()!=owner||state->runtime_identity!=identity||
               state->session.revision()!=revision)return false;
            const auto& rows=state->session.document().brake_studies;
            const auto old=std::ranges::find(rows,study.id,&Study::id);
            if(old!=rows.end()&&*old==study)return true;
            auto next=state->session.document();
            if(old==rows.end())next.brake_studies.push_back(study);
            else next.brake_studies.at(old-rows.begin())=study;
            workspace::commit_part_document_metadata(workspace_,owner,std::move(next));
            return true;
        },this,playback);
    if(playback&&editable&&PrintWorkspace::active_brake(*this)){
        if(PrintWorkspace::brake_ready(*this)){
            dialog->play_result(print_workspace_->brake_playback_->result);
        }else{
            // The player consumes the verified sequence and tool meshes. A
            // changed setup or Part calculation requires explicit preparation.
            auto current=[this,owner,identity,revision,id,generation=part->session.data_generation()]{
                const auto* part=workspace_.open_part(owner);
                const auto* study=PrintWorkspace::active_brake(*this);
                return study&&study->id==id&&part&&part->runtime_identity==identity&&
                    part->session.revision()==revision&&part->session.data_generation()==generation;
            };
            dialog->prepared=[this,current](std::shared_ptr<Work> result){
                if(current())print_workspace_->brake_playback_=std::make_shared<BrakePlayback>(BrakePlayback{std::move(result),current});
            };
            dialog->prepare_result();
        }
    }
    if(!editable)dialog->show_submission_error(tr("Invalid press brake setup."));
    const auto enabled=tabs_->isEnabled();tabs_->setEnabled(false);
    properties_dialog_=dialog;rebuild_application_toolbar();
    connect(dialog,&QDialog::finished,this,[this,enabled,owner,revision,id,playback]{
        tabs_->setEnabled(enabled);properties_dialog_=nullptr;
        if(auto* part=workspace_.open_part(owner);part&&part->session.revision()!=revision){
            if(!playback&&id.empty()&&!part->session.document().brake_studies.empty()){
                PrintWorkspace::brake(*this,part->session.document().brake_studies.back().id);
                return;
            }
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        }
        rebuild_application_toolbar();
    });
    dialog->show();
}
} // namespace zima::app
