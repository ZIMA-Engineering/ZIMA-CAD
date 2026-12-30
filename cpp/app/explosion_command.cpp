#include "assembly_workspace_window.hpp"
#include "playback_controls.hpp"
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/document/metadata.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QCheckBox>
#include <QApplication>
#include <QDialogButtonBox>
#include <zima/ui/reference_cell.hpp>
#include <QComboBox>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QTreeWidget>
#include <algorithm>
#include <cmath>

namespace zima::app {
namespace {
using View=assembly::ExplodedView;
using Step=assembly::ExplosionStep;
using Model=assembly::AssemblyDocument;
using Spin=ui::DecimalDoubleSpinBox;
QString label(const std::string& s){return QString::fromStdString(s);}
using Types=std::map<std::string,std::string>;

class ExplosionEditor final:public ui::PropertiesSubWindow,private PlaybackControls {
    Model source_;
    View draft_;
    std::function<const Types&()> types_;
    viewer::MeshView& view_;
    std::function<void(const View&)> commit_;
    QTableWidget* members_{};
    QLineEdit *title_{},*stepName_{};
    QComboBox *steps_{},*base_{};
    QCheckBox *lock_{},*reverse_{};
    Spin *x_{},*y_{},*z_{},*distance_{},*turns_{},*seconds_{},*speed_{},*px_{},*py_{},*pz_{};
    QLabel* status_{};
    QPushButton *up_{},*down_{},*remove_{};
    QTimer timer_;
    QElapsedTimer clock_;
    std::optional<assembly::ExplosionPlayer> player_;
    std::vector<bool> shown_;
    std::vector<std::size_t> slots_;
    std::vector<kernel::RigidTransform> poses_;
    std::vector<double> ends_;
    double timeSeconds_{};
    bool loading_{},active_{},isolated_{};
    Step* step(){
        int i=steps_->currentIndex();
        return i>=0&&i<int(draft_.steps.size())?&draft_.steps[i]:nullptr;
    }
    void warn(){
        status_->setText(tr("Check step names, components, axis and duration."));
    }
    void sample(double time) {
        if(!player_||ends_.empty())return;
        timeSeconds_=std::clamp(time,0.,ends_.back());
        int i=int(std::lower_bound(ends_.begin(),ends_.end(),timeSeconds_)-ends_.begin());
        const auto start=i?ends_[i-1]:0.;
        const auto position=timeSeconds_==ends_[i]?double(i+1):
            i+std::clamp((timeSeconds_-start)/draft_.steps[i].seconds,0.,1.);
        show_playback(timer_.isActive(),timeSeconds_/ends_.back(),ends_.back());
        if(i!=steps_->currentIndex()) {
            const QSignalBlocker block(steps_);steps_->setCurrentIndex(i);populate();
        }
        try {
            auto current=player_->sample(position);
            if(isolated_&&step()) {
                std::set<std::string> keep(step()->group.begin(),step()->group.end());
                for(size_t j=0;j<current.visible.size();++j)
                    if(!keep.contains(source_.components[j].occurrence_id))current.visible[j]=false;
            }
            if(shown_!=current.visible||(!slots_.empty()&&!view_.rigid_motion_active())) {
                if(active_)view_.end_rigid_motion();
                active_=false;
                auto scene=source_;
                slots_.clear();
                std::vector<std::string> paths;
                for(size_t j=0;j<scene.components.size();++j) {
                    auto& c=scene.components[j];c.visible=current.visible[j];
                    if(!c.visible||c.suppressed||c.source_missing)continue;
                    slots_.push_back(j);
                    paths.push_back(assembly::InstancePath{}.child(c.occurrence_id).encoded());
                }
                view_.set_mesh(scene.build_scene(),false);
                active_=!paths.empty()&&view_.begin_rigid_motion(std::move(paths));
                shown_=std::move(current.visible);
            }
            poses_.clear();
            for(auto slot:slots_)poses_.push_back(current.poses[slot]);
            if(!slots_.empty()&&(!active_||!view_.set_rigid_motion_poses(poses_))) {
                timer_.stop();status_->setText(tr("Motion preview unavailable."));return;
            }
            status_->setText(tr("Presentation only. Collisions have not been checked."));
        }catch(const std::exception&){timer_.stop();warn();}
    }
    void rebuild(){
        timer_.stop();player_.reset();ends_.clear();
        if(draft_.steps.empty()){
            finish();view_.set_mesh(source_.build_scene(),false);show_playback(false,0.,0.);warn();return;
        }
        try {
            player_.emplace(source_,draft_);
            double t=0;
            for(const auto& s:draft_.steps)ends_.push_back(t+=s.seconds);
            if(step())sample(ends_[steps_->currentIndex()]);
        }catch(const std::exception&){warn();}
    }
    void populate(){
        loading_=true;
        int i=steps_->currentIndex();
        auto* s=step();
        up_->setEnabled(i>0&&s&&!s->locked&&!draft_.steps[i-1].locked);
        down_->setEnabled(s&&i+1<int(draft_.steps.size())&&!s->locked&&!draft_.steps[i+1].locked);
        remove_->setEnabled(s&&!s->locked);
        lock_->setEnabled(s);lock_->setChecked(s&&s->locked);
        bool edit=s&&!s->locked;
        members_->setEnabled(edit);stepName_->setEnabled(edit);
        for(auto* field:{x_,y_,z_,distance_,turns_,seconds_,px_,py_,pz_})field->setEnabled(edit);
        if(s) {
            stepName_->setText(label(s->name));
            x_->setValue(s->axis.x);y_->setValue(s->axis.y);z_->setValue(s->axis.z);
            px_->setValue(s->pivot.x);py_->setValue(s->pivot.y);pz_->setValue(s->pivot.z);
            distance_->setValue(s->travel);turns_->setValue(s->turns);seconds_->setValue(s->seconds);
        }else stepName_->clear();
        std::set<std::string> group;
        if(s)group.insert(s->group.begin(),s->group.end());
        for(int j=0;j<members_->rowCount();++j) {
            const auto& c=source_.components[j];
            const auto& id=c.occurrence_id;
            auto* item=members_->item(j,0);
            auto* visibility=static_cast<QComboBox*>(members_->cellWidget(j,1));
            bool valid=!c.suppressed&&!c.source_missing;
            item->setFlags(valid&&id!=draft_.base?Qt::ItemIsEnabled|Qt::ItemIsUserCheckable:Qt::NoItemFlags);
            item->setCheckState(group.contains(id)?Qt::Checked:Qt::Unchecked);
            visibility->setEnabled(valid);
            visibility->setCurrentIndex(s&&s->visibility.contains(id)?(s->visibility.at(id)?1:2):0);
        }
        loading_=false;
    }
    void list(int index) {
        {
            QSignalBlocker block(steps_);steps_->clear();
            for(auto& s:draft_.steps)steps_->addItem(label(s.name));
            steps_->setCurrentIndex(std::clamp(index,-1,steps_->count()-1));
        }
        populate();rebuild();
    }
    bool submit()override{
        timer_.stop();
        draft_.name=title_->text().trimmed().toStdString();
        try {
            assembly::ExplosionPlayer test(source_,draft_);
            if(!test.sample(double(draft_.steps.size())).poses.empty())commit_(draft_);
            else return false;
            return true;
        }catch(const std::exception&){show_submission_error(tr("Check step names, components, axis and duration."));return false;}
    }
public:
    void finish(){timer_.stop();if(active_)view_.end_rigid_motion();active_=false;shown_.clear();slots_.clear();}
    ExplosionEditor(const Model& model,View draft,std::function<const Types&()> types,viewer::MeshView& view,
            std::function<void(const View&)> save,QWidget* parent)
        :PropertiesSubWindow(tr("Exploded view"),parent),source_(model),draft_(std::move(draft)),
        types_(std::move(types)),view_(view),commit_(std::move(save)) {
        setAttribute(Qt::WA_DeleteOnClose);setObjectName("explosionEditor");set_initial_size({660,650});
        auto line=[&](){auto* row=new QHBoxLayout;content_layout()->addLayout(row);return row;};
        auto button=[&](QHBoxLayout* l,QString name,auto fn){
            auto* b=new QPushButton(name,this);l->addWidget(b);
            connect(b,&QPushButton::clicked,this,fn);return b;
        };
        auto* l=line();
        l->addWidget(new QLabel(tr("Name")));title_=new QLineEdit(label(draft_.name));l->addWidget(title_,1);
        l->addWidget(new QLabel(tr("Fixed component")));base_=new QComboBox;l->addWidget(base_,1);
        base_->addItem(tr("None"),QString{});
        for(auto& c:source_.components)if(!c.suppressed&&!c.source_missing)
            base_->addItem(label(c.name),label(c.occurrence_id));
        base_->setCurrentIndex(base_->findData(label(draft_.base)));
        connect(base_,&QComboBox::currentIndexChanged,this,[this]{
            const auto id=base_->currentData().toString().toStdString();
            for(auto& s:draft_.steps)if(s.locked&&std::ranges::find(s.group,id)!=s.group.end()){
                QSignalBlocker block(base_);base_->setCurrentIndex(base_->findData(label(draft_.base)));warn();return;
            }
            if(!id.empty()){
                for(auto& s:draft_.steps)std::erase(s.group,id);
                std::erase_if(draft_.steps,[](const auto& s){return s.group.empty()&&s.visibility.empty()&&!s.locked;});
            }
            draft_.base=id;list(steps_->currentIndex());
        });
        button(l,tr("Suggest steps"),[this]{
            draft_=assembly::suggest_explosion(source_,types_(),draft_);
            QSignalBlocker block(base_);base_->setCurrentIndex(base_->findData(label(draft_.base)));
            list(int(draft_.steps.size())-1);
        });
        l=line();steps_=new QComboBox;steps_->setObjectName("explosionSteps");l->addWidget(steps_,1);
        button(l,tr("Add step"),[this]{
            const int pos=steps_->currentIndex()+1;
            Step s;s.id=kernel::make_stable_id();s.name=(tr("Step %1").arg(draft_.steps.size()+1)).toStdString();
            draft_.steps.insert(draft_.steps.begin()+pos,s);list(pos);
        });
        remove_=button(l,tr("Remove"),[this]{
            int i=steps_->currentIndex();if(!step()||step()->locked)return;
            draft_.steps.erase(draft_.steps.begin()+i);list(i);
        });
        auto move=[this](int n){
            int i=steps_->currentIndex();if(i<0||i+n<0||i+n>=int(draft_.steps.size()))return;
            std::swap(draft_.steps[i],draft_.steps[i+n]);list(i+n);
        };
        up_=button(l,tr("Nahoru"),[move]{move(-1);});up_->setIcon(ui::reference_arrow_icon(Qt::UpArrow));
        down_=button(l,tr("Dolů"),[move]{move(1);});down_->setIcon(ui::reference_arrow_icon(Qt::DownArrow));
        l=line();l->addWidget(new QLabel(tr("Step name")));stepName_=new QLineEdit;l->addWidget(stepName_,1);
        lock_=new QCheckBox(tr("Lock step"));l->addWidget(lock_);
        connect(lock_,&QCheckBox::toggled,this,[this](bool on){if(!loading_&&step()){step()->locked=on;populate();}});
        connect(stepName_,&QLineEdit::textEdited,this,[this](const QString& name){
            if(!step())return;step()->name=name.toStdString();steps_->setItemText(steps_->currentIndex(),name);rebuild();
        });
        auto field=[&](QHBoxLayout* row,const QString& name,auto setter,double low=-1.e8,double high=1.e8){
            row->addWidget(new QLabel(name));auto* spin=new Spin(this);spin->setDecimals(8);spin->setRange(low,high);
            spin->setMinimumWidth(75);spin->setKeyboardTracking(false);row->addWidget(spin,1);
            connect(spin,&QDoubleSpinBox::valueChanged,this,[this,setter](double v){
                if(!loading_&&step()){setter(*step(),v);rebuild();}
            });return spin;
        };
        l=line();l->addWidget(new QLabel(tr("Direction")));
        x_=field(l,"X",[](Step& s,double v){s.axis.x=v;});
        y_=field(l,"Y",[](Step& s,double v){s.axis.y=v;});
        z_=field(l,"Z",[](Step& s,double v){s.axis.z=v;});
        l=line();l->addWidget(new QLabel(tr("Pivot (mm)")));
        px_=field(l,"X",[](Step& s,double v){s.pivot.x=v;});
        py_=field(l,"Y",[](Step& s,double v){s.pivot.y=v;});
        pz_=field(l,"Z",[](Step& s,double v){s.pivot.z=v;});
        l=line();distance_=field(l,tr("Travel (mm)"),[](Step& s,double v){s.travel=v;});
        distance_->setObjectName("explosionTravel");
        turns_=field(l,tr("Turns"),[](Step& s,double v){s.turns=v;});
        seconds_=field(l,tr("Duration (s)"),[](Step& s,double v){s.seconds=v;},.01,86400);
        members_=new QTableWidget(int(model.components.size()),2);members_->setObjectName("explosionGroup");
        members_->setHorizontalHeaderLabels({tr("Move together"),tr("Visibility")});
        members_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        members_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        members_->setMinimumHeight(115);content_layout()->addWidget(members_,1);
        for(int i=0;i<int(model.components.size());++i){
            const auto& c=model.components[i];auto* item=new QTableWidgetItem(label(c.name));
            item->setToolTip(label(c.occurrence_id));members_->setItem(i,0,item);
            auto* box=new QComboBox;box->addItems({tr("Keep visibility"),tr("Show"),tr("Hide")});members_->setCellWidget(i,1,box);
            connect(box,&QComboBox::currentIndexChanged,this,[this,id=c.occurrence_id](int j){
                if(loading_||!step())return;
                if(j)step()->visibility[id]=j==1;else step()->visibility.erase(id);
                rebuild();
            });
        }
        connect(members_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){
            if(loading_||!step()||item->column())return;
            auto& g=step()->group;auto& id=source_.components[item->row()].occurrence_id;
            std::erase(g,id);if(item->checkState()==Qt::Checked)g.push_back(id);
            rebuild();
        });
        connect(steps_,&QComboBox::currentIndexChanged,this,[this]{populate();rebuild();});
        l=line();
        auto seek=[this](int n){
            if(ends_.empty())return;
            timer_.stop();
            auto pos=n<0?std::lower_bound(ends_.begin(),ends_.end(),timeSeconds_):
                         std::upper_bound(ends_.begin(),ends_.end(),timeSeconds_);
            if(n<0)sample(pos==ends_.begin()?0:*std::prev(pos));
            else sample(pos==ends_.end()?ends_.back():*pos);
        };
        button(l,"|◀",[this]{timer_.stop();sample(0);})->setToolTip(tr("First step"));
        button(l,"◀",[seek]{seek(-1);})->setToolTip(tr("Previous step"));
        button(l,"▶",[seek]{seek(1);})->setToolTip(tr("Next step"));
        button(l,"▶|",[this]{timer_.stop();if(!ends_.empty())sample(ends_.back());})->setToolTip(tr("Last step"));
        reverse_=new QCheckBox(tr("Reverse"));l->addWidget(reverse_);
        auto* isolate=new QCheckBox(tr("Group only"));l->addWidget(isolate);
        connect(isolate,&QCheckBox::toggled,this,[this](bool on){isolated_=on;sample(timeSeconds_);});
        speed_=new Spin(this);speed_->setDecimals(2);speed_->setRange(.01,100);speed_->setValue(1.);
        speed_->setToolTip(tr("Playback speed"));speed_->setSingleStep(.25);speed_->setSuffix(" ×");l->addWidget(speed_);
        add_playback(this,content_layout(),"explosion",true);
        connect(play_,&QAction::triggered,this,[this]{
            if(!player_||ends_.empty())return;
            if(reverse_->isChecked()&&timeSeconds_<=0)timeSeconds_=ends_.back();
            if(!reverse_->isChecked()&&timeSeconds_>=ends_.back())timeSeconds_=0;
            clock_.start();timer_.start(16);sample(timeSeconds_);
        });
        connect(&timer_,&QTimer::timeout,this,[this]{
            if(!player_||ends_.empty()){timer_.stop();return;}
            double t=timeSeconds_+clock_.restart()*.001*speed_->value()*(reverse_->isChecked()?-1:1);
            if(t<=0||t>=ends_.back())timer_.stop();
            sample(t);
        });
        connect(pause_,&QAction::triggered,this,[this]{timer_.stop();sample(timeSeconds_);});
        connect(stop_,&QAction::triggered,this,[this]{timer_.stop();sample(0);});
        connect(timeline_,&QSlider::valueChanged,this,[this](int v){timer_.stop();if(!ends_.empty())sample(ends_.back()*v/1000.);});
        status_=new QLabel;status_->setWordWrap(true);content_layout()->addWidget(status_);
        list(int(draft_.steps.size())-1);
    }
};
}

void AssemblyWorkspaceWindow::show_explosion(const std::string& key) {
    if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty()||viewer_->rigid_motion_active())return;
    const auto id=workspace_.displayed_document_id();
    auto* opened=workspace_.open_assembly(id);
    if(!opened||workspace_.active_document_id()!=id)return;
    const auto& d=opened->session.document();
    if(d.components.empty()){state_->setText(tr("Insert a component first."));return;}
    View draft;
    if(!key.empty()){
        auto it=std::ranges::find(d.exploded_views,key,&View::id);
        if(it==d.exploded_views.end())return;
        draft=*it;
    }
    // Loading an existing presentation requires only occurrence IDs.
    // Read optional Part types once, when an automatic proposal is requested.
    auto types=[this,id,cache=std::optional<Types>{}]() mutable -> const Types& {
        if(cache)return *cache;
        auto& types=cache.emplace();
        auto* owner=workspace_.open_assembly(id);
        if(!owner)return types;
        std::map<std::filesystem::path,std::string> files;
        for(const auto& c:owner->session.document().components)if(!c.suppressed&&!c.source_missing&&c.visible&&c.source_kind==assembly::ComponentSourceKind::Part){
            if(auto* part=workspace_.open_part(c.source_document_id)){
                const auto& values=part->session.document().user_parameters;
                if(values.contains("part.type"))types[c.occurrence_id]=values.at("part.type");
            }else if(!c.source_path.empty()){
                auto file=c.source_path;
                if(file.is_relative())file=owner->path.parent_path()/file;
                auto [i,inserted]=files.try_emplace(file);
                if(inserted)try {
                    auto p=document::read_native_user_parameters(file);
                    if(p.flat.contains("part.type"))i->second=p.flat.at("part.type");
                }catch(const std::exception&){} // Unknown type falls back to radial motion.
                types[c.occurrence_id]=i->second;
            }
        }
        return types;
    };
    if(key.empty()){
        draft.name=(tr("Exploded view")+" "+QString::number(d.exploded_views.size()+1)).toStdString();
        draft=assembly::suggest_explosion(d,types(),draft);
    }
    auto commit=[this,id,identity=opened->runtime_identity,rev=opened->session.revision(),generation=opened->session.data_generation()](const View& value){
        auto* owner=workspace_.open_assembly(id);
        if(!owner||owner->runtime_identity!=identity||owner->session.revision()!=rev||
           owner->session.data_generation()!=generation||id!=workspace_.active_document_id()||
           id!=workspace_.displayed_document_id())throw std::invalid_argument("Invalid exploded view.");
        auto next=owner->session.document();
        auto& views=next.exploded_views;
        for(auto& v:views)if(v.name==value.name&&v.id!=value.id)throw std::invalid_argument("Invalid exploded view.");
        auto it=std::ranges::find(views,value.id,&View::id);
        if(it==views.end())views.push_back(value);
        else if(*it==value)return;
        else *it=value;
        owner->session.commit(std::move(next));
    };
    viewer_->clear_selection();tree_->clearSelection();tree_->setProperty("commandSelectionActive",true);
    auto* editor=new ExplosionEditor(d,std::move(draft),std::move(types),*viewer_,commit,this);
    explosion_dialog_=editor;properties_dialog_=editor;
    connect(editor,&QDialog::finished,this,[this,editor]{
        if(explosion_dialog_!=editor)return;
        editor->finish();explosion_dialog_=nullptr;
        if(properties_dialog_==editor)properties_dialog_=nullptr;
        tree_->setProperty("commandSelectionActive",false);
        preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    editor->show();
}

void AssemblyWorkspaceWindow::append_explosion_rows(QTreeWidgetItem* parent){
    auto* opened=workspace_.open_assembly(workspace_.displayed_document_id());
    if(!opened)return;
    for(const auto& v:opened->session.document().exploded_views) {
        auto* row=new QTreeWidgetItem(parent,{label(v.name)});
        row->setData(0,Qt::UserRole,label(v.id));row->setData(0,Qt::UserRole+3,"exploded-view");
        row->setIcon(0,resource_tree_icon("exploded-view"));
        try{assembly::ExplosionPlayer check(opened->session.document(),v);}
        catch(const std::exception&){row->setToolTip(0,tr("Missing exploded view component."));row->setForeground(0,QColor("#e25748"));}
    }
}

bool AssemblyWorkspaceWindow::explosion_menu(QTreeWidgetItem* item,const QPoint& position){
    if(!item||item->data(0,Qt::UserRole+3)!="exploded-view")return false;
    auto id=workspace_.displayed_document_id(),key=item->data(0,Qt::UserRole).toString().toStdString();
    auto* owner=workspace_.open_assembly(id);
    if(properties_dialog_||workspace_.active_document_id()!=id||!owner)return true;
    const auto rev=owner->session.revision();
    QMenu menu(this);
    auto* edit=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));
    auto* duplicate=menu.addAction(tr("Copy exploded view"));
    auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
    auto* chosen=exec_tree_menu(menu,item,position);
    if(!chosen||id!=workspace_.active_document_id()||!(owner=workspace_.open_assembly(id))||owner->session.revision()!=rev)return true;
    if(chosen==edit){show_explosion(key);return true;}
    auto next=owner->session.document();
    auto& views=next.exploded_views;
    auto it=std::ranges::find(views,key,&View::id);if(it==views.end())return true;
    if(chosen==remove)views.erase(it);
    else if(chosen==duplicate){
        auto copy=*it;copy.id=kernel::make_stable_id();
        int n=2;do{copy.name=it->name+" ("+std::to_string(n++)+")";}while(std::ranges::find(views,copy.name,&View::name)!=views.end());
        views.push_back(std::move(copy));
    }else return true;
    owner->session.commit(std::move(next));preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    return true;
}
int AssemblyWorkspaceWindow::verify_explosion_ui(const std::filesystem::path& directory) {
    auto check=[](bool pass,int line){
        if(!pass)throw std::runtime_error("Explosion dialog line "+std::to_string(line));
    };
    const auto id=workspace_.displayed_document_id();
    auto file=directory/"Nut.prtz";
    std::filesystem::copy_file("config/lib/02-ENGINEERING-TABLES/05-FASTENERS/05-NUTS/07-LOCKING/NILN-ISO10511-M08.0.prtz",
                              file,std::filesystem::copy_options::overwrite_existing);
    std::vector<kernel::BodyResult> bodies;
    auto part=document::PartDocument::load(file,&bodies);
    const auto pid=part.document_id;
    workspace_.add_part(std::move(part),std::move(bodies),file);
    workspace_.activate(id);
    const auto a=workspace_.insert_open_part(id,pid,"Nut A");
    const auto b=workspace_.insert_open_part(id,pid,"Nut B");
    auto& session=workspace_.open_assembly(id)->session;
    resize(1500,950);show();
    refresh_tabs();refresh_scene();QApplication::processEvents();
    check(viewer_->isValid(),__LINE__);
    auto before=session.revision();
    auto* create=findChild<QAction*>("createExplosionAction");
    check(create&&create->isEnabled(),__LINE__);create->trigger();QApplication::processEvents();
    auto* d=explosion_dialog_.data();
    check(d!=nullptr,__LINE__);
    check(viewer_->rigid_motion_active(),__LINE__);
    auto* field=d->findChild<QDoubleSpinBox*>("explosionTravel");
    auto* members=d->findChild<QTableWidget*>("explosionGroup");
    check(field&&members&&members->rowCount()==2,__LINE__);
    field->setValue(42.);
    auto* visibility=static_cast<QComboBox*>(members->cellWidget(0,1));
    visibility->setCurrentIndex(2);
    check(viewer_->rigid_motion_active(),__LINE__);
    for(const char* action:{"explosionPlayAction","explosionPauseAction","explosionStopAction"}){
        auto* playback=d->findChild<QAction*>(action);check(playback,__LINE__);
        playback->trigger();QApplication::processEvents();
    }
    check(session.revision()==before&&viewer_->rigid_motion_active(),__LINE__);
    const auto accept=[](QDialog* dialog){
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QApplication::processEvents();
    };
    accept(d);
    check(!explosion_dialog_&&!viewer_->rigid_motion_active()&&session.document().exploded_views.size()==1,__LINE__);
    const auto saved=session.document().exploded_views.front();
    check(saved.base==a&&saved.steps.size()==1&&saved.steps[0].travel==42.
          &&saved.steps[0].group==std::vector<std::string>{b}&&!saved.steps[0].visibility.at(a),__LINE__);
    check(session.document().components[0].visible&&session.document().components[1].visible,__LINE__);
    const auto rev=session.revision();
    auto items=tree_->findItems(label(saved.name),Qt::MatchExactly|Qt::MatchRecursive);
    check(!items.empty(),__LINE__);
    tree_->itemDoubleClicked(items.front(),0);QApplication::processEvents();
    check(explosion_dialog_!=nullptr,__LINE__);
    accept(explosion_dialog_.data());
    check(!explosion_dialog_&&session.revision()==rev,__LINE__);
    show_explosion(saved.id);check(explosion_dialog_!=nullptr,__LINE__);
    explosion_dialog_->findChild<QDoubleSpinBox*>("explosionTravel")->setValue(82.);
    explosion_dialog_->reject();QApplication::processEvents();
    check(!viewer_->rigid_motion_active()&&session.revision()==rev,__LINE__);
    check(session.undo()&&session.document().exploded_views.empty()&&session.redo()
          &&session.document().exploded_views.front()==saved,__LINE__);
    qInfo("Exploded view creation, playback, visibility, edit, Cancel, Undo/Redo PASS");
    return 0;
}
} // namespace zima::app
