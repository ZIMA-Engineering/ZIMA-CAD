#include "assembly_workspace_window.hpp"
#include "assembly_scene_reference.hpp"
#include "component_file_dialog.hpp"
#include "reference_display.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/document/component_source.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <zima/workspace/component_set_edit.hpp>
#include "gui_verification.hpp"
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace zima::app {
namespace {
namespace cs=workspace::component_set;
using Ref=cs::Reference;
using Layer=assembly::SetLayer;

class SetSection final : public QWidget {
public:
    using QWidget::QWidget;
    std::array<QStringList,2> names;
    QString depth;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int x=width()/2,mid=height()/2;
        const auto text=palette().color(QPalette::Text);
        p.setPen(text);
        p.drawText(QRect(0,mid-12,x-92,24),Qt::AlignVCenter|Qt::AlignRight,depth);
        p.setBrush(palette().color(QPalette::Mid));
        for(int i:{-1,1})p.drawRect(QRect(x+(i>0?14:-84),mid-15,70,30));
        p.setPen(QPen(text,1,Qt::DashDotLine));
        p.drawLine(x,0,x,height());
        for(int side:{0,1}){
            const auto& list=names[side];
            const int h=std::min(17,(mid-17)/int(std::max<qsizetype>(1,list.size())));
            for(int i=0;i<list.size();++i){
                const int y=mid+(side?16+i*h:-16-(i+1)*h);
                const int w=34+i%3*12;
                p.setPen(palette().color(QPalette::Base));p.setBrush(side?QColor(57,167,174):QColor(73,154,225));
                p.drawRect(x-w,y,2*w,h);
                if(h>=12){
                    p.setPen(text);
                    p.drawText(QRect(x+72,y,x-75,h),Qt::AlignVCenter,p.fontMetrics().elidedText(list[i],Qt::ElideMiddle,x-80));
                }
            }
        }
    }
};

enum Operation { Create, Edit, Copy, Detach, DetachAll, Dissolve };
class SetDialog final:public ui::PropertiesSubWindow {
    const cs::Assembly original_;
    workspace::Workspace scratch_;
    const bool copy_;
    cs::Set draft_;
    using SeatKey=std::pair<std::array<Ref,4>,std::optional<double>>;
    std::optional<SeatKey> preview_seat_;
    std::optional<cs::Grip> grip_;
    std::set<std::string> automatic_washers_;
    std::map<std::string,std::vector<cs::WasherRow>> washer_tables_;
    std::optional<Ref> measured_axis_;
    std::optional<double> bore_;
    std::optional<cs::Size> thread_;
    const std::vector<cs::WasherRow>& washers(const std::string& generic){
        auto [it,inserted]=washer_tables_.try_emplace(generic);
        if(inserted)try{it->second=cs::washer_rows(scratch_,generic);}catch(const std::exception&){}
        return it->second;
    }
    std::map<std::tuple<std::string,std::string,std::string>,cs::Member> port_cache_;
    cs::Sources sources_;
    std::vector<Ref> extra_;
    workspace::ModelingConfirmation confirmation_;
    int active_=-1;
    std::set<int> inspected_;
    std::string selected_;
    QComboBox *sets_,*action_;
    QLineEdit* name_;
    QCheckBox* manual_;
    ui::UnitDoubleSpinBox* length_;
    QTableWidget* refs_;
    QTableWidget* tables_[2]{};
    QPushButton* add_[2]{};
    QPushButton* arrows_[2]{};
    SetSection* section_;
    QLabel* status_;
    bool pending_file_{};
    Operation action()const{return Operation(action_->currentData().toInt());}
    bool linked()const{return !draft_.master.empty()&&!copy_;}
    bool editing()const{return action()==Create||action()==Edit||action()==Copy;}
    static QString text(const std::string& str){return QString::fromStdString(str);}
    void dirty(){confirmation_.clear();status_->clear();}
    auto& ref(int i){return i<4?draft_.supports.at(i):extra_.at(i-4);}
    bool allowed(int i,const Ref& r)const{
        if(r.kind.empty()||!lookup)return false;
        const auto support=lookup(r);
        return support&&workspace::port_support_allowed(i>=4?1:i==3?0:i,*support);
    }
    void refresh_refs(){
        refs_->setRowCount(4+int(extra_.size())+(copy_&&!draft_.master.empty()&&!draft_.supports[1].kind.empty()));
        const QStringList labels{tr("Seating face"),tr("Axis or cylindrical face"),tr("Clocking direction (optional)"),tr("Opposite seating face")};
        for(int i=0;i<refs_->rowCount();++i){
            const bool last=i>=4+int(extra_.size());
            const Ref row=last?Ref{}:ref(i);
            const bool filled=!row.kind.empty(),valid=allowed(i,row);
            refs_->setRowHidden(i,i==3&&draft_.grip_mm.has_value());
            refs_->setItem(i,0,new QTableWidgetItem(i<4?labels[i]:tr("Additional bore")));
            auto* indicator=ui::build_reference_row_indicator([this,i]{
                if(i>=4){
                    extra_.erase(extra_.begin()+i-4);
                    std::set<int> now;
                    for(auto n:inspected_)if(n!=i)now.insert(n>i?n-1:n);
                    inspected_=std::move(now);
                }else{ref(i)={};inspected_.erase(i);}
                active_=i;dirty();refresh_refs();
            });
            ui::set_reference_row_populated(indicator,filled&&(i==2||i>=4));
            refs_->setCellWidget(i,1,indicator);
            auto* cell=new ui::ReferenceCellItem(filled&&label?label(row):QStringLiteral("…"));
            if(filled){
                const auto key=text(row.instance_path+" / "+row.owner_id+" / "+row.semantic_key);
                cell->set_reference(key);cell->setToolTip(key);
                cell->set_missing(!valid);
            }
            cell->set_active_input(i==active_);cell->set_inspected(inspected_.contains(i));
            refs_->setItem(i,2,cell);
            auto* eye=ui::build_reference_inspection_button(valid,inspected_.contains(i),[this,i](bool on){
                if(on)inspected_.insert(i);else inspected_.erase(i);
                refresh_refs();
            });
            refs_->setCellWidget(i,3,ui::centered_cell_widget(eye));
        }
        refs_->setFixedHeight(32*std::min(6,refs_->rowCount()-int(draft_.grip_mm.has_value()))+4);
        if(active_>=0)refs_->scrollToItem(refs_->item(active_,2));
        if(changed)changed();
        SeatKey key{draft_.supports,draft_.grip_mm};
        if(preview_seat_!=key){
            preview_seat_=std::move(key);
            section_->depth.clear();grip_.reset();
            try{
                grip_=cs::bearings(original_,draft_);
                if(grip_)section_->depth=QLocale().toString(grip_->length,'g',7)+" mm";
            }catch(const std::exception&){}
            refresh_size();
            section_->update();
        }
    }
    cs::Source source(const Layer& layer)const{
        if(const auto it=sources_.find(layer.occurrence);it!=sources_.end())return it->second;
        if(copy_){
            const auto master=cs::find_set(original_,draft_.master);
            if(master!=original_.component_sets.end())for(int k:{0,1})for(std::size_t j=0;j<draft_.sides[k].size();++j)
                if(draft_.sides[k][j].occurrence==layer.occurrence)
                    if(const auto* p=original_.find_occurrence(master->sides[k][j].occurrence))return cs::source_of(*p);
        }
        if(const auto* part=original_.find_occurrence(layer.occurrence))return cs::source_of(*part);
        return {};
    }
    void update_source(const std::string& id,const cs::Source& s){
        const auto* old=original_.find_occurrence(id);
        if(old&&s==cs::source_of(*old))sources_.erase(id);else sources_[id]=s;
        dirty();
    }
    QStringList ports(const cs::Source& s)const{
        QStringList result;
        const auto read=[&](const auto& model){
            const auto options=document::RelationProgram(model.relations).routing_ports();
            for(const auto& port:options)result<<text(port.name);
        };
        if(auto* part=scratch_.open_part(s.generic))read(part->session.document());
        else if(auto* a=scratch_.open_assembly(s.generic))read(a->session.document());
        return result;
    }
    cs::Member preview_member(const Layer& layer){
        const auto s=source(layer);
        if(automatic_washers_.contains(layer.occurrence)&&s.row.empty())throw std::runtime_error(cs::bad_size);
        const auto& rows=washers(s.generic);
        const auto washer=std::ranges::find(rows,s.row,&cs::WasherRow::id);
        const auto id=s.row.empty()||layer.automatic_length?s.generic:s.generic+":family:"+s.row;
        const auto key=std::tuple{id,layer.contact,layer.outside};
        if(const auto i=port_cache_.find(key);i!=port_cache_.end())return i->second;
        // Never evaluate a new solid for an interactive estimate. Use only a
        // previously calculated source or an already hydrated variant.
        const auto read=[&]{
            if(washer!=rows.end()&&((layer.contact=="A"&&layer.outside=="B")||
                                     (layer.contact=="B"&&layer.outside=="A"))){
                // Only the seat distance and size enter the length estimate.
                // Confirmation resolves both real ports of the chosen row.
                using namespace kernel::sheet_material;
                auto m=preview_generic(s.generic,layer);
                m.size=washer->nominal;
                m.ports.outside.point=add(m.ports.contact.point,mul(m.ports.outside.outward,washer->thickness));
                return m;
            }
            if(scratch_.open_part(id))return preview_generic(id,layer);
            for(const auto& item:original_.components)if(item.source_document_id==id)
                return cs::member(scratch_,item,layer);
            throw std::runtime_error(cs::missing);
        };
        return port_cache_.emplace(key,read()).first->second;
    }
    cs::Member preview_generic(const std::string& id,const Layer& layer){
        const auto* part=scratch_.open_part(id);
        if(!part)throw std::runtime_error(cs::missing);
        auto geometry=document::component_source(part->session.document(),part->session.calculated_boundaries());
        auto item=cs::Assembly::create_part_occurrence("Preview",id,part->path,kernel::BodySnapshot(std::move(geometry)));
        return cs::member(scratch_,item,layer);
    }
    void refresh_washers(){
        if(automatic_washers_.empty())return;
        const auto& axis=draft_.supports[1];
        if(measured_axis_!=axis){
            measured_axis_=axis;
            bore_.reset();thread_.reset();
            if(axis.kind=="face")try{
                thread_=cs::bore_thread(scratch_,original_,axis);
                bore_=read_bore(axis);
            }catch(const std::exception&){thread_.reset();bore_.reset();}
        }
        for(int side:{0,1})for(int i=0;i<int(draft_.sides[side].size());++i){
            const auto& layer=draft_.sides[side][i];
            if(!automatic_washers_.contains(layer.occurrence))continue;
            auto s=source(layer);
            const auto* match=cs::match_washer(washers(s.generic),bore_,thread_);
            const auto row=match?match->id:std::string{};
            if(s.row!=row){s.row=row;update_source(layer.occurrence,s);}
            auto* field=qobject_cast<QComboBox*>(tables_[side]->cellWidget(index_of(side,i),3));
            if(!field)continue;
            const auto index=field->findData(QStringLiteral("__auto_size__"));
            const auto name=match?field->itemText(field->findData(text(row))):QStringLiteral("…");
            field->setItemText(index,tr("Automatic")+" · "+name);
            field->setCurrentIndex(index);
        }
    }
    void refresh_size(){
        refresh_washers();
        for(int side:{0,1}){
            const auto& layers=draft_.sides[side];
            for(int i=0;i<int(layers.size());++i)if(layers[i].automatic_length){
                auto* field=qobject_cast<QComboBox*>(tables_[side]->cellWidget(index_of(side,i),3));
                if(!field)continue;
                int index=-1;
                if(grip_)try{
                    const auto result=cs::solve(scratch_,original_,draft_,true,grip_,
                        [this](const Layer& layer){return preview_member(layer);});
                    if(result.automatic==&layers[i]){
                        const auto options=cs::options(scratch_,source(layers[i]).generic);
                        index=field->findData(text(cs::fitted_row(original_,result,options)));
                    }
                }catch(const std::exception&){}
                field->setPlaceholderText(QStringLiteral("…"));
                field->setCurrentIndex(index);
                auto& names=section_->names[side];
                if(i<names.size())names[i]=index<0?QStringLiteral("…"):field->currentText();
            }
        }
        section_->update();
    }
    void choose(int side,int index){
        if(pending_file_||!file_picker)return;
        auto* picker=file_picker();
        pending_file_=true;setEnabled(false);
        connect(picker,&QDialog::finished,this,[this,picker,side,index](int code){
            pending_file_=false;setEnabled(true);raise();
            if(code==QDialog::Accepted)add_file(side,index,std::filesystem::u8path(picker->selected_file().toStdString()));
        });
        picker->show();picker->raise();
    }
    int index_of(int side,int row)const{return side?row:int(draft_.sides[0].size())-1-row;}
    void move(int delta){
        for(int side:{0,1}){
            auto& layers=draft_.sides[side];
            const auto it=std::ranges::find(layers,selected_,&Layer::occurrence);
            if(it==layers.end())continue;
            const int n=int(it-layers.begin())+(side?delta:-delta);
            if(n>=0&&n<int(layers.size())){std::iter_swap(it,layers.begin()+n);dirty();refresh_layers();}
            break;
        }
    }
    void refresh_layers(){
        const bool edit=editing()&&!linked()&&!copy_;
        for(auto* a:arrows_)a->setEnabled(false);
        for(int side:{0,1}){
            auto& layers=draft_.sides[side];
            auto* table=tables_[side];
            auto& names=section_->names[side];
            names.clear();
            table->setEnabled(edit);add_[side]->setEnabled(edit);
            table->setRowCount(int(layers.size()));
            // Keep the two stacks together even in a tall Properties window.
            // Additional rows scroll once the compact viewport is full.
            const int rows=std::clamp(table->rowCount(),1,4);
            table->setFixedHeight(table->horizontalHeader()->sizeHint().height()+
                rows*table->verticalHeader()->defaultSectionSize()+2*table->frameWidth());
            for(int i=0;i<int(layers.size());++i){
                auto& item=layers[i];
                const int row=index_of(side,i);
                const auto key=item.occurrence;
                auto s=source(item);
                const auto file=text(document::path_to_utf8(s.file.filename()));
                names<<file;
                auto* order=new QCheckBox;
                order->setChecked(key==selected_);
                table->setCellWidget(row,0,ui::centered_cell_widget(order));
                connect(order,&QCheckBox::clicked,this,[this,key](bool on){selected_=on?key:"";refresh_layers();});
                if(key==selected_&&edit){
                    arrows_[0]->setEnabled(row>0);arrows_[1]->setEnabled(row+1<table->rowCount());
                }
                auto* remove=ui::build_reference_row_indicator([this,side,i,key]{
                    auto& stack=draft_.sides[side];
                    stack.erase(stack.begin()+i);sources_.erase(key);automatic_washers_.erase(key);
                    if(selected_==key)selected_.clear();
                    dirty();refresh_layers();
                });
                ui::set_reference_row_populated(remove,true);
                table->setCellWidget(row,1,remove);
                auto* open=new QPushButton(file,table);
                open->setToolTip(text(document::path_to_utf8(s.file)));
                table->setCellWidget(row,2,open);
                connect(open,&QPushButton::clicked,this,[this,side,i]{choose(side,i);});
                auto* family=new QComboBox(table);
                family->addItem(tr("Generic"),QString{});
                table->setCellWidget(row,3,family);
                QStringList choices;
                bool can_fit=false;
                try{
                    if(!scratch_.find(s.generic)&&cs::load(scratch_,s.file)!=s.generic)throw std::runtime_error(cs::missing);
                    choices=ports(s);
                    const auto variants=workspace::family_table(scratch_,s.generic);
                    for(const auto& v:variants.instances)family->addItem(text(v.name),text(v.id));
                    if(!washers(s.generic).empty())
                        family->insertItem(0,tr("Automatic"),QStringLiteral("__auto_size__"));
                    else if(scratch_.open_part(s.generic)&&family->count()>1)
                        can_fit=!cs::options(scratch_,s.generic).empty();
                }catch(const std::exception&){}
                family->setCurrentIndex(family->findData(text(s.row)));
                family->setEnabled(!item.automatic_length&&family->count()>1);
                connect(family,&QComboBox::activated,this,[this,side,i,family](int){
                    const auto& layer=draft_.sides[side][i];
                    if(family->currentData()==QStringLiteral("__auto_size__")){
                        automatic_washers_.insert(layer.occurrence);dirty();
                    }else{
                        automatic_washers_.erase(layer.occurrence);
                        auto updated=source(layer);updated.row=family->currentData().toString().toStdString();
                        update_source(layer.occurrence,updated);
                    }
                    refresh_size();
                });
                for(int j:{0,1}){
                    auto* port=new QComboBox(table);
                    port->addItems(choices);
                    const auto current=text(j?item.outside:item.contact);
                    if(!choices.contains(current))port->addItem(current);
                    port->setCurrentText(current);
                    table->setCellWidget(row,j+4,port);
                    connect(port,&QComboBox::activated,this,[this,side,i,j,port](int){
                        auto& layer=draft_.sides[side][i];
                        auto& a=j?layer.outside:layer.contact;
                        auto& b=j?layer.contact:layer.outside;
                        const auto value=port->currentText().toStdString();
                        if(b==value)b=a;
                        a=value;dirty();refresh_layers();
                    });
                }
                auto* automatic=new QCheckBox;
                automatic->setChecked(item.automatic_length);
                automatic->setEnabled(can_fit||item.automatic_length);
                table->setCellWidget(row,6,ui::centered_cell_widget(automatic));
                connect(automatic,&QCheckBox::clicked,this,[this,side,i](bool on){
                    draft_.sides[side][i].automatic_length=on;dirty();refresh_layers();
                });
                auto* independent=new QCheckBox;
                independent->setEnabled(scratch_.open_part(s.generic)!=nullptr);
                independent->setChecked(s.independent);
                table->setCellWidget(row,7,ui::centered_cell_widget(independent));
                connect(independent,&QCheckBox::clicked,this,[this,side,i](bool on){
                    const auto& layer=draft_.sides[side][i];
                    auto updated=source(layer);updated.independent=on;
                    update_source(layer.occurrence,updated);
                });
            }
        }
        refresh_size();
    }
    void reset(){
        dirty();inspected_.clear();sources_.clear();automatic_washers_.clear();extra_.clear();selected_.clear();
        const auto key=sets_->currentData().toString().toStdString();
        const auto pos=cs::find_set(original_,key);
        if(pos==original_.component_sets.end()){
            draft_={};draft_.id=kernel::make_stable_id();
            draft_.name=tr("Set %1").arg(original_.component_sets.size()+1).toStdString();
        }else{
            draft_=*pos;
            if(copy_){
                draft_=cs::copy_of(*pos,{});
            }
        }
        const QSignalBlocker block(action_);
        action_->clear();
        if(copy_)action_->addItem(tr("Copy set"),Copy);
        else if(pos==original_.component_sets.end())action_->addItem(tr("Insert set"),Create);
        else{
            if(linked())action_->addItem(tr("Detach this copy"),Detach);
            else action_->addItem(tr("Edit set"),Edit);
            const auto group=linked()?draft_.master:key;
            if(std::ranges::any_of(original_.component_sets,[&](const auto& a){return a.master==group;}))
                action_->addItem(tr("Detach all copies"),DetachAll);
            else if(!draft_.unresolved)action_->addItem(tr("Dissolve set"),Dissolve);
        }
        {const QSignalBlocker a(manual_),b(length_),c(name_);
            name_->setText(text(draft_.name));manual_->setChecked(draft_.grip_mm.has_value());
            length_->setValue(draft_.grip_mm.value_or(20.));}
        mode();
    }
    void mode(){
        dirty();active_=editing()?(copy_?1:action()==Create?0:-1):-1;
        name_->setEnabled(editing()&&!copy_);manual_->setEnabled(editing());
        length_->setEnabled(editing()&&manual_->isChecked());refs_->setEnabled(editing());
        refresh_refs();refresh_layers();
    }
    bool submit()override{
        if(pending_file_)return false;
        try{
            length_->interpretText();
            if(draft_.name.empty()||(copy_&&draft_.master.empty()))throw std::runtime_error(cs::missing);
            if(editing())for(const auto& side:draft_.sides)for(const auto& layer:side)
                if(automatic_washers_.contains(layer.occurrence)&&source(layer).row.empty())
                    throw std::runtime_error("Select a washer variant manually. The cylinder does not identify a unique size.");
            commit(action(),draft_,sources_,extra_,confirmation_);
            return true;
        }catch(const std::exception& e){status_->setText(tr(e.what()));return false;}
    }
public:
    std::function<ComponentFileDialog*()> file_picker;
    std::function<void()> changed;
    std::function<void(Operation,const cs::Set&,const cs::Sources&,const std::vector<Ref>&,workspace::ModelingConfirmation&)> commit;
    std::function<std::optional<workspace::PortSupport>(const Ref&)> lookup;
    std::function<std::optional<double>(const Ref&)> read_bore;
    std::function<QString(const Ref&)> label;
    std::vector<Ref> inspected(){
        std::vector<Ref> result;
        for(int i:inspected_)if(allowed(i,ref(i)))result.push_back(ref(i));
        return result;
    }
    bool accepts(const Ref& r)const{return active_>=0&&!pending_file_&&allowed(active_,r);}
    void pick(const Ref& r){
        if(!accepts(r))return;
        if(copy_&&(active_==1||active_>=4)){
            if(std::ranges::find(extra_,r)!=extra_.end()||draft_.supports[1]==r){
                status_->setText(tr(cs::duplicate));return;
            }
        }
        if(active_>=4+int(extra_.size()))extra_.push_back({});
        ref(active_)=r;inspected_.erase(active_);
        if(draft_.supports[0].kind.empty())active_=0;
        else if(draft_.supports[1].kind.empty())active_=1;
        else if(!draft_.grip_mm&&draft_.supports[3].kind.empty())active_=3;
        else active_=copy_?4+int(extra_.size()):-1;
        dirty();refresh_refs();
    }
    void end_entry(){active_=-1;refresh_refs();}
    void add_file(int side,int i,const std::filesystem::path& path){
        try{
            const auto generic=cs::load(scratch_,path);
            cs::Source s{path,generic};
            const auto choices=ports(s);
            if(choices.size()<2)throw std::runtime_error(cs::bad_ports);
            auto& stack=draft_.sides.at(side);
            auto& layer=i<0?stack.emplace_back():stack.at(i);
            if(i<0)layer.occurrence=kernel::make_stable_id();
            const bool standard=choices.contains("A")&&choices.contains("B");
            layer.contact=standard?"A":choices[0].toStdString();
            layer.outside=standard?"B":choices[1].toStdString();
            layer.automatic_length=false;
            automatic_washers_.erase(layer.occurrence);
            if(!washers(generic).empty())automatic_washers_.insert(layer.occurrence);
            else try{layer.automatic_length=!cs::options(scratch_,generic).empty();}catch(const std::exception&){}
            update_source(layer.occurrence,s);refresh_layers();
        }catch(const std::exception& e){status_->setText(tr(e.what()));}
    }
    SetDialog(QWidget* parent,const workspace::Workspace& live,const cs::Assembly& doc,bool copy,const std::string& existing)
        :PropertiesSubWindow(copy?tr("Copy set"):tr("Insert set"),parent),original_(doc),scratch_(live),copy_(copy){
        setObjectName("componentSetDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("originSelectionBound",true);
        auto* layout=content_layout();
        auto* head=new QHBoxLayout;layout->addLayout(head);
        sets_=new QComboBox(this);sets_->setObjectName("componentSetList");
        if(!copy)sets_->addItem(tr("New set"),QString{});
        for(std::size_t n=0;n<doc.component_sets.size();++n){
            const auto& item=doc.component_sets[n];
            if(copy&&(!item.master.empty()||item.unresolved))continue;
            sets_->addItem(QString::number(n+1)+"  "+text(item.name),text(item.id));
        }
        if(!existing.empty())sets_->setCurrentIndex(sets_->findData(text(existing)));
        action_=new QComboBox(this);action_->setObjectName("componentSetAction");
        name_=new QLineEdit(this);name_->setObjectName("componentSetName");
        head->addWidget(sets_,1);head->addWidget(action_);head->addWidget(name_,1);
        refs_=new QTableWidget(4,4,this);refs_->setObjectName("componentSetSupports");
        refs_->setSelectionMode(QAbstractItemView::NoSelection);
        refs_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        ui::install_reference_cell_delegate(refs_);
        refs_->horizontalHeader()->hide();
        refs_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        refs_->verticalHeader()->setDefaultSectionSize(32);
        refs_->horizontalHeader()->setMinimumSectionSize(26);
        refs_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        refs_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        refs_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        refs_->setColumnWidth(1,32);refs_->setColumnWidth(3,32);
        layout->addWidget(refs_);
        connect(refs_,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(column==2){active_=row;refresh_refs();}
        });
        auto* grip=new QHBoxLayout;layout->addLayout(grip);
        manual_=new QCheckBox(tr("Enter grip length"),this);manual_->setObjectName("componentSetManual");
        length_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
        length_->setObjectName("componentSetGrip");length_->setRange(.0001,1e7);
        grip->addWidget(manual_);grip->addWidget(length_);grip->addStretch();
        connect(manual_,&QCheckBox::toggled,this,[this](bool on){
            if(on){
                draft_.grip_mm=length_->value();draft_.supports[3]={};inspected_.erase(3);
                if(active_==3)active_=-1;
            }else{draft_.grip_mm.reset();active_=3;}
            length_->setEnabled(on);dirty();refresh_refs();
        });
        connect(length_,&QDoubleSpinBox::valueChanged,this,[this](double v){
            if(manual_->isChecked()){draft_.grip_mm=v;dirty();refresh_refs();}
        });
        section_=new SetSection(this);section_->setFixedHeight(122);
        layout->addWidget(section_);
        for(int i:{0,1}){
            auto* row=new QHBoxLayout;layout->addLayout(row);
            row->addWidget(new QLabel(i?tr("Lower stack"):tr("Upper stack"),this));row->addStretch();
            add_[i]=new QPushButton(tr("Add component…"),this);row->addWidget(add_[i]);
            connect(add_[i],&QPushButton::clicked,this,[this,i]{choose(i,-1);});
            auto* t=tables_[i]=new QTableWidget(0,8,this);
            t->setObjectName(i?"componentSetLower":"componentSetUpper");
            t->setHorizontalHeaderLabels({{},{},tr("Component"),tr("Variant"),tr("Contact port"),tr("Outer port"),tr("Auto length"),tr("Copy")});
            t->setSelectionMode(QAbstractItemView::NoSelection);t->setEditTriggers(QAbstractItemView::NoEditTriggers);
            t->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);t->verticalHeader()->setDefaultSectionSize(34);
            t->horizontalHeader()->setMinimumSectionSize(28);
            t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
            for(int col:{0,1}){t->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Fixed);t->setColumnWidth(col,30);}
            for(int col:{2,3})t->horizontalHeader()->setSectionResizeMode(col,QHeaderView::Stretch);
            layout->addWidget(t);
        }
        auto* order=new QHBoxLayout;layout->addLayout(order);order->addStretch();
        for(int i:{0,1}){
            arrows_[i]=new QPushButton(ui::reference_arrow_icon(i?Qt::DownArrow:Qt::UpArrow),i?tr("Dolů"):tr("Nahoru"),this);
            order->addWidget(arrows_[i]);connect(arrows_[i],&QPushButton::clicked,this,[this,i]{move(i?1:-1);});
        }
        status_=new QLabel(this);status_->setObjectName("componentSetStatus");status_->setWordWrap(true);
        layout->addWidget(status_);
        connect(sets_,&QComboBox::currentIndexChanged,this,[this]{reset();});
        connect(action_,&QComboBox::currentIndexChanged,this,[this]{mode();});
        connect(name_,&QLineEdit::textChanged,this,[this](const QString& name){draft_.name=name.trimmed().toStdString();dirty();});
        set_initial_size({916,810});
    }
    void initialize(){reset();}
};
} // namespace

void AssemblyWorkspaceWindow::show_component_set(bool copy,const std::string& existing){
    if(properties_dialog_||!active_sketch_id_.empty()||section_dialog_)return;
    const auto id=workspace_.active_document_id();
    auto* opened=workspace_.open_assembly(id);
    if(!opened)return;
    const auto& doc=opened->session.document();
    if(copy&&std::ranges::none_of(doc.component_sets,[](const auto& a){return a.master.empty()&&!a.unresolved;})){
        state_->setText(tr("Insert a set before copying it."));return;
    }
    const auto prefix=workspace_.active_occurrence_path();
    const auto parent=assembly::InstancePath::decode(prefix);
    auto* dialog=new SetDialog(this,workspace_,doc,copy,existing);
    dialog->commit=[this,id,identity=opened->runtime_identity,generation=opened->session.data_generation(),prefix](
            Operation op,const cs::Set& draft,const cs::Sources& sources,const std::vector<Ref>& extra,
            workspace::ModelingConfirmation& confirmation){
        auto* state=workspace_.open_assembly(id);
        if(!state||state->runtime_identity!=identity||state->session.data_generation()!=generation||
           id!=workspace_.active_document_id()||prefix!=workspace_.active_occurrence_path())throw std::runtime_error(cs::missing);
        if(op==Dissolve||op==Detach||op==DetachAll){
            auto next=state->session.document();
            if(op==Dissolve)cs::dissolve(next,draft.id);else cs::detach(next,draft.id,op==DetachAll);
            state->session.commit(std::move(next));
        }else{
            cs::publish(workspace_,kernel_,id,draft,sources,extra,confirmation);
        }
    };
    dialog->file_picker=[this]{return ComponentFileDialog::source_picker(application_settings_,
        QString::fromStdString(document::path_to_utf8(working_directory_)),this,tr("Zdrojový soubor"),
        [this](const QString& path){return file_manager_native_parameters(path);});};
    const auto global=[parent](const Ref& r){
        document::RoutingPort port;port.references[0]=r;
        return workspace::occurrence_port(port,parent).references[0];
    };
    dialog->lookup=[this,global](const Ref& r)->std::optional<workspace::PortSupport>{
        const auto* packet=prepared_displayed_assembly_references(workspace_,*viewer_);
        return packet?workspace::port_support(global(r),*packet):std::nullopt;
    };
    dialog->read_bore=[this,global](const Ref& r)->std::optional<double>{
        const auto* packet=prepared_displayed_assembly_references(workspace_,*viewer_);
        return packet?cs::bore_diameter(global(r),*packet):std::nullopt;
    };
    dialog->label=[this,global](const Ref& r){
        if(const auto* packet=prepared_displayed_assembly_references(workspace_,*viewer_))
            if(const auto value=reference_display_label(global(r),*packet))return *value;
        return QString::fromStdString(r.semantic_key);
    };
    properties_dialog_=dialog;properties_dialog_instance_path_=prefix;
    tree_->setProperty("commandSelectionActive",true);
    const auto previous_filter=viewer_->selection_filter();
    const auto set_filter=[this](viewer::SelectionFilter filter){
        const QSignalBlocker blocker(selection_filter_combo_);
        selection_filter_combo_->setCurrentIndex(int(filter));
        viewer_->set_selection_filter(filter);
    };
    set_filter(viewer::SelectionFilter::All);
    viewer_->set_original_container_selection(false);
    viewer_->set_selection_contract({viewer::CandidateKind::Face,viewer::CandidateKind::Axis});
    const auto local=[parent](const viewer::ViewerCandidate& c)->std::optional<Ref>{
        if(c.kind!=viewer::CandidateKind::Axis&&c.kind!=viewer::CandidateKind::Face)return {};
        auto path=assembly::InstancePath::decode(c.instance_path);
        const auto& root=parent.occurrence_ids;
        if(path.occurrence_ids.size()<root.size()||!std::equal(root.begin(),root.end(),path.occurrence_ids.begin()))return {};
        path.occurrence_ids.erase(path.occurrence_ids.begin(),path.occurrence_ids.begin()+root.size());
        return Ref{c.kind==viewer::CandidateKind::Axis?"axis":"face",c.owner_id,c.semantic_key,path.encoded()};
    };
    viewer_->set_candidate_filter([dialog,local](const auto& c){
        const auto ref=local(c);return ref&&dialog->accepts(*ref);
    },false);
    dialog->changed=[this,dialog,global]{
        viewer_->clear_selection();
        std::vector<viewer::ViewerCandidate> faces;
        std::set<viewer::EdgeKey> axes;
        for(const auto& r:dialog->inspected()){
            const auto ref=global(r);
            if(ref.kind=="axis")axes.insert({ref.owner_id,ref.semantic_key,ref.instance_path});
            else faces.push_back({viewer::CandidateKind::Face,0,0,ref.owner_id,ref.semantic_key,
                ref.instance_path,viewer::CandidateGeometry::OriginalReference});
        }
        viewer_->set_inspected_faces(std::move(faces));
        viewer_->set_constraint_reference_highlights({},std::move(axes));
    };
    feature_reference_pick_=[dialog,local](const auto& c){if(const auto ref=local(c))dialog->pick(*ref);};
    feature_reference_end_=[dialog]{dialog->end_entry();};
    connect(dialog,&QDialog::finished,this,[this,dialog,previous_filter,set_filter](int result){
        dialog->changed={};feature_reference_pick_={};feature_reference_end_={};
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
        viewer_->set_inspected_faces({});viewer_->set_constraint_reference_highlights({},{});
        viewer_->set_candidate_filter({});viewer_->clear_selection();set_filter(previous_filter);
        tree_->setProperty("commandSelectionActive",false);
        if(result==QDialog::Accepted)refresh_tabs();
        preserve_view_on_refresh_=true;refresh_scene();update_application_actions();rebuild_application_toolbar();
    });
    dialog->initialize();update_application_actions();rebuild_application_toolbar();dialog->show();
}
#include "component_set_ui_verification.inc"
} // namespace zima::app
