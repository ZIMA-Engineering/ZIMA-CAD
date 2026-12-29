#include "assembly_workspace_window.hpp"
#include "playback_controls.hpp"
#include "workspace/workspace_internal.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/cam/press_brake_geometry.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/press_brake_profile.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/viewer/mesh_view.hpp>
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
#include <QThreadPool>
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
    std::atomic<bool> stop{},done{};
    pb::Plan plan;
};
Station standard_station(double width){
    const auto id=kernel::make_stable_id();
    return {id,{{id+"-P","ideal-punch","",-.5*width,width,false}},
               {{id+"-V","ideal-die","",-.5*width,width,false}},16.,.5,1.,35.};
}
pb::Setup setup(const Station& s){
    return {s.punches.front().id,s.dies.front().id,s.support_span_mm,s.shoulder_mm,s.nose_mm,s.lift_mm};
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
    tools.die_half_width_mm=std::max(20.,set.opening_mm*.5+10.);
    tools.height_mm=std::max(60.,set.opening_mm);
    tools.punch=resolve(station.punches.front().source,"ideal-punch");
    tools.die=resolve(station.dies.front().source,"ideal-die");
    if(!machine.empty()){
        if(machine==station.punches.front().source||machine==station.dies.front().source)
            throw std::invalid_argument("Invalid press brake setup.");
        tools.bed.push_back(resolve(machine,"").value());
    }
    return tools;
}
bool supported(const Station& s){
    return s.punches.size()==1&&s.dies.size()==1&&(s.punches[0].source=="ideal-punch"||s.punches[0].source.starts_with("body:"))&&
        (s.dies[0].source=="ideal-die"||s.dies[0].source.starts_with("body:"))&&s.punches[0].variant.empty()&&s.dies[0].variant.empty()&&
        !s.punches[0].reverse&&!s.dies[0].reverse;
}
// Only the player uses triangles. It takes the same pose used for collision
// checks. Tool meshes are stationary or translated with the ram.
struct Visibility {
    bool punch,die,frame;
};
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
    const double g=strip.gauge_mm*.5,w=strip.width_mm*.5;
    for(std::size_t n=0;n<p.stations.size();++n){
        const auto& row=p.stations[n];
        const auto segments=std::max(1,static_cast<int>(std::ceil(std::abs(row.turn)*36.)));
        const auto face=[&](unsigned a,unsigned b,unsigned c,unsigned d,unsigned side){
            mesh.triangles.insert(mesh.triangles.end(),{a,b,c,a,c,d});
            const auto key=strip.bands[n].id+"/"+std::to_string(side);
            const auto* owner=involved(strip.bands[n].id)?"collision":strip.bands[n].id==bend?"bend":"sheet";
            for(int i=0;i<2;++i)mesh.triangle_references.push_back({owner,key,{}});
        };
        for(int i=0;i<=segments;++i){
            const auto f=row.frame(double(i)/segments);
            const auto k=static_cast<std::uint32_t>(mesh.vertices.size());
            mesh.vertices.insert(mesh.vertices.end(),{f.at(0.,-g,-w),f.at(0.,g,-w),f.at(0.,g,w),f.at(0.,-g,w)});
            if(i==0&&n==0)face(k,k+3,k+2,k+1,4);
            if(i==segments&&n+1==p.stations.size())face(k,k+1,k+2,k+3,5);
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
    QComboBox *body_{},*station_{};
    QDoubleSpinBox *span_{},*shoulder_{},*nose_{},*lift_{},*gap_{};
    QLabel *message_{},*phase_{},*note_{};
    QTableWidget* order_{};
    QPushButton *run_{},*add_{},*remove_{},*prev_{},*next_{};
    viewer::MeshView* view_{};
    std::vector<std::pair<QLabel*,const char*>> labels_;
    QTimer poll_,tick_;
    QElapsedTimer clock_;
    std::shared_ptr<Work> work_;
    std::vector<pb::Operation> plan_;
    std::map<std::size_t,pb::ToolMeshes> meshes_;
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
        return QString("%1   %2°").arg(1+static_cast<int>(i/2)).arg(locale().toString(b.turn_rad*180./std::numbers::pi,'f',1));
    }
    void invalidate(){
        if(filling_)return;
        if(work_)work_->stop=true;
        work_.reset();poll_.stop();tick_.stop();plan_.clear();meshes_.clear();
        obstruction_.reset();
        view_->set_mesh({});phase_->clear();
        report("Check the bend order before playback.");
        run_->setText(tr("Calculate"));
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(body_->currentIndex()>=0);
        transport(false);
    }
    void transport(bool enabled){
        for(auto* a:{play_,pause_,stop_})a->setEnabled(enabled);
        timeline_->setEnabled(enabled);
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
    void select_station(int i){
        if(i<0)return;
        filling_=true;
        const auto& s=draft_.stations.at(i);
        for(auto* box:{upper_,lower_}){
            const auto& ref=box==upper_?s.punches[0].source:s.dies[0].source;
            box->clear();box->addItem(tr("Default"),box==upper_?"ideal-punch":"ideal-die");
            for(const auto& item:solids_)if(item.id!=draft_.body_id)
                box->addItem(item.name,QString::fromStdString("body:"+item.id));
            box->setCurrentIndex(box->findData(QString::fromStdString(ref)));
            box->setPlaceholderText(tr("Missing tool body"));
        }
        span_->setValue(s.support_span_mm);shoulder_->setValue(s.shoulder_mm);
        nose_->setValue(s.nose_mm);lift_->setValue(s.lift_mm);
        remove_->setEnabled(draft_.stations.size()>1);
        filling_=false;
    }
    void station_list(int at){
        const QSignalBlocker block(station_);
        station_->clear();
        for(int j=0;j<int(draft_.stations.size());++j)station_->addItem(tooling_name(j));
        station_->setCurrentIndex(at);select_station(at);populate_order();
    }
    void source_changed(){
        invalidate();
        run_->setEnabled(body_->currentIndex()>=0);
        if(body_->currentIndex()<0){
            report("Select an unmodified sheet profile with straight bends.");
            populate_order();return;
        }
        draft_.body_id=strip().body_id;
        machine_->clear();machine_->addItem(tr("Tools only"),QString());
        for(const auto& item:solids_)if(item.id!=draft_.body_id)
            machine_->addItem(item.name,QString::fromStdString("body:"+item.id));
        machine_->setCurrentIndex(draft_.machine.empty()?0:machine_->findData(QString::fromStdString(draft_.machine)));
        machine_->setPlaceholderText(tr("Missing machine body"));
        if(draft_.stations.empty())draft_.stations.push_back(standard_station(strip().width_mm));
        for(auto& station:draft_.stations)for(auto* tool:{&station.punches.front(),&station.dies.front()}){
            tool->start_mm=-.5*strip().width_mm;tool->length_mm=strip().width_mm;
        }
        std::vector<document::BrakeStep> order;
        for(const auto& b:strip().bands)if(b.turn_rad!=0.)
            order.push_back({b.id,draft_.stations.front().id});
        const auto sorted=[](const auto& rows){
            std::vector<std::string> ids;
            for(const auto& row:rows)ids.push_back(row.bend_id);
            std::ranges::sort(ids);return ids;
        };
        if(sorted(order)!=sorted(draft_.order))draft_.order=std::move(order);
        station_list(0);
    }
    void calculate(){
        if(work_){invalidate();return;}
        invalidate();
        pb::Search options;
        for(const auto& s:draft_.stations)options.setups.push_back(setup(s));
        for(const auto& step:draft_.order){
            const auto it=std::ranges::find(draft_.stations,step.station_id,&Station::id);
            if(it==draft_.stations.end())return;
            options.locked.emplace_back();
            if(step.locked)options.locked.back()=pb::Operation{step.bend_id,std::size_t(it-draft_.stations.begin()),step.reverse};
        }
        auto task=work_=std::make_shared<Work>();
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
                task->plan=pb::solve(part,options,[&](const auto& state,const pb::Operation& op,bool forward){
                    if(task->stop){options.deadline=std::chrono::steady_clock::time_point::min();return pb::Trial{};}
                    const auto& s=options.setups[op.setup];
                    return pb::verify_stroke(part,state,op,s,tools[op.setup],limits,forward);
                });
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
        if(!work_||!work_->done)return;
        auto task=std::move(work_);poll_.stop();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(true);run_->setText(tr("Calculate"));
        const auto& result=task->plan;
        if(result.operations.empty()){
            if(result.obstruction){
                obstruction_=result.obstruction;
                meshes_=std::move(task->meshes);
                display_obstruction(true);
            }
            report(result.status==pb::Status::Infeasible?"No feasible sequence with these tools and locks.":
                              "Verification incomplete. No sequence confirmed.");
            return;
        }
        saved_.reset();shown_.reset();
        meshes_=std::move(task->meshes);plan_=result.operations;
        for(std::size_t i=0;i<plan_.size();++i){
            const auto& op=plan_[i];
            draft_.order[i]={op.bend,draft_.stations[op.setup].id,op.reversed,draft_.order[i].locked};
        }
        populate_order();
        report("Stroke and axial withdrawal checked. Free space outside the tools is assumed.");
        transport(true);show_frame(0.,true);
    }
    void display_obstruction(bool fit){
        const auto& op=obstruction_->operation;
        const auto& contact=obstruction_->contact;
        const auto& mesh=meshes_.at(op.setup);
        auto pose=pb::stroke(strip(),obstruction_->before,op,setup(draft_.stations.at(op.setup)),
                             contact.phase,contact.fraction);
        place_axially(pose,mesh,contact.phase);
        view_->set_mesh(scene(strip(),pose,mesh,op.bend,visibility(),&contact),fit);
        view_->set_transient_points({contact.location});
        if(fit)orient();
        show_obstruction();
    }
    void place_axially(pb::Placement& p,const pb::ToolMeshes& mesh,pb::Phase phase)const{
        if(phase!=pb::Phase::Insert&&phase!=pb::Phase::Withdraw)return;
        const double nominal=1.05*strip().width_mm;
        const double length=std::max(nominal,strip().width_mm*.55-mesh.minimum_z+draft_.clearance_mm);
        for(auto& row:p.stations)row.start.origin.z*=length/nominal;
    }
    QString phase_name(pb::Phase phase)const{
        switch(phase){
        case pb::Phase::Insert:return tr("Axial feed");
        case pb::Phase::Approach:return tr("Approach");
        case pb::Phase::Bend:return tr("Forming");
        case pb::Phase::Retract:return tr("Retract");
        case pb::Phase::Withdraw:return tr("Withdrawal");
        }
        return {};
    }
    void show_obstruction(){
        const auto& op=obstruction_->operation;
        const auto& contact=obstruction_->contact;
        const auto& s=draft_.stations.at(op.setup);
        auto label=[&](const std::string& id){
            if(id==s.punches.front().id)return tr("Punch");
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
            const auto& mesh=meshes_.at(op.setup);
            points.insert(points.end(),mesh.bed.vertices.begin(),mesh.bed.vertices.end());
            points.insert(points.end(),mesh.frame.vertices.begin(),mesh.frame.vertices.end());
            for(auto q:mesh.ram.vertices){q.y+=s.lift_mm+strip().gauge_mm;points.push_back(q);}
            for(int step=0;step<=8;++step){
                const auto p=pb::stroke(strip(),state,op,s,pb::Phase::Bend,step/8.);
                for(const auto& row:p.stations)for(double u:{0.,.5,1.})
                    for(double z:{-.5,.5})points.push_back(row.frame(u).at(0.,0.,strip().width_mm*z));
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
        const double span=std::max({(high.x-low.x)/std::max(1.,aspect),high.y-low.y,high.z-low.z});
        view_->fit_points({{x,y-.5*span,z},{x,y+.5*span,z}});
        orient();
    }
    void orient(){
        // Machine Y is vertical. Set the initial orientation synchronously,
        // keeping subsequent user navigation intact while scrubbing.
        auto camera=view_->camera_state();
        const auto rotation=QQuaternion::fromAxisAndAngle(1,0,0,10.F)*
                            QQuaternion::fromAxisAndAngle(0,1,0,-18.F);
        camera[0]=rotation.scalar();camera[1]=rotation.x();
        camera[2]=rotation.y();camera[3]=rotation.z();
        view_->set_camera_state(camera);
    }
    void show_frame(double cursor,bool fit=false){
        if(plan_.empty())return;
        cursor_=std::clamp(cursor,0.,1.);
        const auto pos=cursor_*plan_.size();
        const auto i=std::min(static_cast<std::size_t>(pos),plan_.size()-1);
        const auto fraction=(pos-i)*5.;
        const auto section=std::min(4,static_cast<int>(fraction));
        static constexpr auto phases=std::array{pb::Phase::Insert,pb::Phase::Approach,pb::Phase::Bend,pb::Phase::Retract,pb::Phase::Withdraw};
        auto state=strip().fractions(false);
        for(std::size_t n=0;n<i;++n)state[strip().index(plan_[n].bend)]=1.;
        const auto& op=plan_[i];
        const auto s=setup(draft_.stations.at(op.setup));
        try{
            const auto p=pb::stroke(strip(),state,op,s,phases[section],std::clamp(fraction-section,0.,1.));
            auto placed=p;
            const auto& mesh=meshes_.at(op.setup);
            place_axially(placed,mesh,phases[section]);
            view_->set_mesh(scene(strip(),placed,mesh,op.bend,visibility()),false);
            if(fit)frame_sequence();
            const auto angle=std::abs(p.stations[strip().index(op.bend)].turn)*180./std::numbers::pi;
            phase_->setText(QString("%1 / %2   ·   %3   ·   %4°   ·   %5").arg(i+1).arg(plan_.size())
                .arg(phase_name(phases[section]),locale().toString(angle,'f',1),tooling_name(int(op.setup))));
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
        for(auto* box:{upper_,lower_,machine_})box->setToolTip(tr("3D body in mm. Z follows the bend. Center the working profile at X = 0, Y = 0 and the width at Z = 0."));
        note_->setText(tr("80° working profiles. Only selected geometry is checked. Force and springback are not calculated."));
        add_->setText(tr("Přidat"));remove_->setText(tr("Odstranit"));
        prev_->setText(tr("Previous bend"));next_->setText(tr("Next bend"));
        speed_->setToolTip(tr("Playback speed"));speed_->setAccessibleName(tr("Playback speed"));
        show_punch_->setText(tr("Punch"));show_die_->setText(tr("V die"));show_frame_->setText(tr("Fixed press frame"));
        run_->setText(work_?tr("Stop"):tr("Calculate"));
        play_->setText(tr("Start playback"));pause_->setText(tr("Pause playback"));stop_->setText(tr("Stop playback"));
    }
    void changeEvent(QEvent* e)override{
        PropertiesSubWindow::changeEvent(e);
        if(e->type()==QEvent::LanguageChange&&note_){
            retranslate();station_list(station_->currentIndex());
            if(machine_->count())machine_->setItemText(0,tr("Tools only"));
            machine_->setPlaceholderText(tr("Missing machine body"));
            if(status_key_)report(status_key_);
            if(obstruction_)show_obstruction();
            else if(!plan_.empty())show_frame(cursor_);
        }
    }
    bool submit()override{
        if(work_||body_->currentIndex()<0)return false;
        auto submitted=saved_&&shown_&&*shown_==draft_?*saved_:draft_;
        submitted.name=name_->text().trimmed().toStdString();
        if(submitted.name.empty()||!commit_(submitted)){
            show_submission_error(tr("Invalid press brake study."));return false;
        }
        return true;
    }
public:
    ~BrakeDialog()override{if(work_)work_->stop=true;}
    BrakeDialog(Study draft,std::vector<Source> sources,std::vector<ToolSource> solids,std::function<bool(const Study&)> commit,QWidget* parent)
        :PropertiesSubWindow(tr("Press brake"),parent),draft_(std::move(draft)),sources_(std::move(sources)),solids_(std::move(solids)),commit_(std::move(commit)){
        setObjectName("pressBrakeDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* area=new QHBoxLayout;content_layout()->addLayout(area,1);
        auto* left=new QVBoxLayout;area->addLayout(left);
        auto* form=new QFormLayout;left->addLayout(form);
        auto field=[&](const char* text,QWidget* control){
            auto* label=new QLabel(this);labels_.emplace_back(label,text);
            form->addRow(label,control);
        };
        name_=new QLineEdit(QString::fromStdString(draft_.name),this);field("Název",name_);
        body_=new QComboBox(this);body_->setObjectName("brakeSource");field("Těleso",body_);
        for(const auto& item:sources_)body_->addItem(item.name,QString::fromStdString(item.strip.body_id));
        body_->setCurrentIndex(body_->findData(QString::fromStdString(draft_.body_id)));
        machine_=new QComboBox(this);machine_->setObjectName("brakeFrame");field("Fixed press frame",machine_);
        connect(machine_,&QComboBox::activated,this,[this]{draft_.machine=machine_->currentData().toString().toStdString();invalidate();});
        auto* row=new QHBoxLayout;left->addLayout(row);
        station_=new QComboBox(this);row->addWidget(station_,1);
        add_=new QPushButton(this);remove_=new QPushButton(this);
        row->addWidget(add_);row->addWidget(remove_);
        form=new QFormLayout;left->addLayout(form);
        upper_=new QComboBox(this);upper_->setObjectName("brakePunch");field("Punch",upper_);
        lower_=new QComboBox(this);lower_->setObjectName("brakeDie");field("V die",lower_);
        for(auto* box:{upper_,lower_}){
            connect(box,&QComboBox::activated,this,[this,box]{
                if(filling_||station_->currentIndex()<0)return;
                auto& s=draft_.stations.at(station_->currentIndex());
                auto& tool=box==upper_?s.punches.front():s.dies.front();
                tool.source=box->currentData().toString().toStdString();invalidate();
            });
        }
        auto number=[&](const char* label,const char* key,double minimum){
            auto* box=new QDoubleSpinBox(this);box->setObjectName(key);box->setDecimals(4);box->setRange(minimum,10000.);box->setSuffix(" mm");
            box->setKeyboardTracking(false);field(label,box);return box;
        };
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
            invalidate();draft_.stations.push_back(standard_station(strip().width_mm));
            station_list(int(draft_.stations.size())-1);
        });
        connect(remove_,&QPushButton::clicked,this,[this]{
            const int i=station_->currentIndex();
            if(i<0||draft_.stations.size()<2)return;
            invalidate();const auto id=draft_.stations[i].id;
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
             {"\x1f" "frame",kernel::SurfaceStyle{"#97A792"}},{"\x1f" "bend",kernel::SurfaceStyle{"#A5F45D"}},
             {"\x1f" "collision",kernel::SurfaceStyle{"#F24846"}}});
        right->addWidget(view_,1);
        phase_=new QLabel(this);phase_->setTextFormat(Qt::PlainText);phase_->setWordWrap(true);phase_->setObjectName("brakePhase");right->addWidget(phase_);
        auto* display=new QHBoxLayout;right->addLayout(display);
        const auto toggle=[&](const char* name){
            auto* control=new QCheckBox(this);control->setObjectName(name);control->setChecked(true);
            display->addWidget(control);
            connect(control,&QCheckBox::toggled,this,[this]{
                if(obstruction_)display_obstruction(false);
                else if(!plan_.empty())show_frame(cursor_);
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
        add_playback(this,right,"brake",true);
        message_=new QLabel(this);message_->setWordWrap(true);message_->setObjectName("brakeStatus");
        content_layout()->addWidget(message_);
        note_=new QLabel(this);note_->setWordWrap(true);content_layout()->addWidget(note_);
        connect(run_,&QPushButton::clicked,this,&BrakeDialog::calculate);
        connect(&poll_,&QTimer::timeout,this,&BrakeDialog::collect);
        connect(body_,&QComboBox::currentIndexChanged,this,&BrakeDialog::source_changed);
        connect(play_,&QAction::triggered,this,[this]{
            if(plan_.empty())return;
            from_=cursor_>=1.?0.:cursor_;clock_.start();tick_.start(33);show_frame(from_);
        });
        connect(&tick_,&QTimer::timeout,this,[this]{
            if(!plan_.empty())show_frame(from_+clock_.elapsed()*speed_->currentData().toDouble()/(5000.*plan_.size()));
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
        set_initial_size({1040,650});
    }
};
}
void AssemblyWorkspaceWindow::show_press_brake(const std::string& id,bool remove){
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
    const bool editable=(initial.machine.empty()||initial.machine.starts_with("body:"))&&std::ranges::all_of(initial.stations,supported);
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
        },this);
    if(!editable)dialog->show_submission_error(tr("Invalid press brake setup."));
    const auto enabled=tabs_->isEnabled();tabs_->setEnabled(false);
    properties_dialog_=dialog;rebuild_application_toolbar();
    connect(dialog,&QDialog::finished,this,[this,enabled,owner,revision]{
        tabs_->setEnabled(enabled);properties_dialog_=nullptr;
        if(auto* part=workspace_.open_part(owner);part&&part->session.revision()!=revision){
            preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
        }
        rebuild_application_toolbar();
    });
    dialog->show();
}
} // namespace zima::app
