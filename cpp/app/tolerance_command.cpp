#include "assembly_workspace_window.hpp"
#include "resource_icon.hpp"
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/workspace/tolerance_analysis.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/viewer/measurement.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPdfWriter>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextDocument>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace zima::app {
namespace {
namespace tol=workspace::tolerance;
using Study=tol::ToleranceStudy;
using Term=tol::ToleranceTerm;
using Ref=tol::Ref;
using Vec=kernel::Vec3;
using Studies=std::vector<Study>;
using Optional=std::optional<double>;
QString str(const std::string& value){return QString::fromStdString(value);}
QString number(double n){return QString::number(std::abs(n)<1.e-12?0.:n,'g',12);}
QString cell(Optional n){return n?QString::number(*n,'g',QLocale::FloatingPointShortest):QString{};}
QString span_text(double a,double b){return number(a)+" … "+number(b)+" mm";}
QString status(const Study& s,double a,double b){
    if(!s.required_min&&!s.required_max)return {};
    const bool fail=(s.required_min&&a<*s.required_min-1.e-10)||(s.required_max&&b>*s.required_max+1.e-10);
    return fail?QObject::tr("Fail"):QObject::tr("Pass");
}
QString summary_text(const Study& s,const tol::Result& r){
    if(!r.complete)return QObject::tr("Undefined tolerance");
    return QStringLiteral("Y = %1 mm    ·    WC %2   %3    ·    RSS (±3σ) %4   %5")
        .arg(number(r.nominal),span_text(r.min,r.max),status(s,r.min,r.max),
            span_text(r.mean-3*r.sigma,r.mean+3*r.sigma),status(s,r.mean-3*r.sigma,r.mean+3*r.sigma));
}
const Studies& studies(const workspace::Workspace& w,const std::string& id){
    if(auto* p=w.open_part(id))return p->session.document().tolerance_studies;
    return w.open_assembly(id)->session.document().tolerance_studies;
}
bool writable(const workspace::Workspace& w,const std::string& id){
    return w.active_document_id()==id&&w.displayed_document_id()==id&&
        ((w.open_part(id)&&!w.part_read_only(id))||w.open_assembly(id));
}
auto stamp(const workspace::Workspace& w,const std::string& id){
    const auto get=[](const auto* d){return std::tuple{d->runtime_identity,d->session.revision(),d->session.data_generation()};};
    return w.open_part(id)?get(w.open_part(id)):get(w.open_assembly(id));
}
void save_studies(workspace::Workspace& w,const std::string& id,Studies updated){
    if(!writable(w,id))throw std::invalid_argument("Invalid tolerance analysis.");
    if(studies(w,id)==updated)return;
    document::store_tolerances(updated,nullptr);
    if(auto* part=w.open_part(id)){
        auto next=part->session.document();next.tolerance_studies=std::move(updated);
        part->session.commit(std::move(next),part->session.calculated_boundaries());
    }else{
        auto& session=w.open_assembly(id)->session;
        auto next=session.document();next.tolerance_studies=std::move(updated);
        session.commit(std::move(next));
    }
}
bool same_size(const Term& a,const Term& b){
    return a.path==b.path&&a.owner==b.owner&&a.key==b.key&&a.source==b.source;
}
struct SimulationWork {
    std::atomic_bool canceled{},done{};
    tol::Simulation result;
};
}

class ToleranceDialog final: public ui::PropertiesSubWindow {
    enum Column{Eye,Name,Factor,Nominal,Lower,Upper,Mean,Sigma,Law,Worst,Variance,Columns};
    Study study_;
    tol::Catalogue catalogue_;
    tol::Resolve resolve_;
    std::function<QString(const Ref&)> label_;
    std::function<void(Study)> save_;
    std::array<std::optional<Ref>,4> refs_;
    std::array<ui::ReferenceCellItem*,4> inputs_{};
    std::array<QToolButton*,4> eyes_{};
    std::array<QWidget*,4> indicators_{};
    int active_{-1};
    QTableWidget *references_{},*rows_{};
    QLineEdit *name_{},*low_{},*high_{};
    QComboBox *source_{},*routes_{};
    QLabel *value_{},*gap_{},*results_{},*simulation_{};
    QPushButton *add_{},*remove_{},*run_{},*pdf_{};
    QSpinBox *count_{},*seed_{};
    std::vector<std::vector<Term>> chains_;
    std::optional<tol::Distance> target_,extra_;
    std::vector<std::optional<tol::Distance>> lengths_;
    std::vector<bool> missing_,inspected_;
    int hovered_{-1};
    tol::Result result_;
    bool valid_{};
    std::shared_ptr<SimulationWork> job_;
    QTimer poll_;
    std::function<void()> changed_;

    QHBoxLayout* line(){
        auto* l=new QHBoxLayout;content_layout()->addLayout(l);return l;
    }
    static QLineEdit* field(QHBoxLayout* l,QString label,QString value){
        l->addWidget(new QLabel(label));
        auto* f=new QLineEdit(value);l->addWidget(f,1);return f;
    }
    void add_input(int i){
        references_->setItem(i,0,new QTableWidgetItem(QString::number(i%2+1)));
        auto* input=inputs_[i]=new ui::ReferenceCellItem;
        references_->setItem(i,2,input);
        indicators_[i]=ui::build_reference_row_indicator([this,i]{
            refs_[i].reset();eyes_[i]->setChecked(false);active_=i;changed_pair(i/2);
        });
        references_->setCellWidget(i,1,indicators_[i]);
        eyes_[i]=ui::build_reference_inspection_button(false,false,[this](bool){publish();});
        references_->setCellWidget(i,3,ui::centered_cell_widget(eyes_[i]));
    }
    void publish(){
        for(int i=0;i<4;++i){
            auto* item=inputs_[i];
            if(refs_[i]){
                const auto& r=*refs_[i];
                item->set_reference(str(r.owner_id+r.semantic_key+r.instance_path));item->setText(label_(r));
            }else{
                item->clear_reference();item->setText(i<2?tr("Vyberte entitu…"):tr("Gap"));
            }
            item->set_active_input(i==active_);item->set_inspected(eyes_[i]->isChecked());
            item->set_missing(refs_[i]&&refs_[i^1]&&!(i<2?target_:extra_));
            ui::set_reference_row_populated(indicators_[i],bool(refs_[i]));
            eyes_[i]->setEnabled(bool(refs_[i]));
        }
        references_->viewport()->update();
        if(changed_)changed_();
    }
    std::optional<tol::Distance> separation(const Ref& a,const Ref& b,std::optional<Vec> axis={})const{
        auto one=resolve_(a),two=resolve_(b);
        if(!one||!two||a==b)return {};
        return tol::distance(*one,*two,axis);
    }
    void changed_pair(int pair,bool initial=false){
        if(!pair){
            if(!initial)study_.direction.reset();
            target_=refs_[0]&&refs_[1]?separation(*refs_[0],*refs_[1],study_.direction):std::nullopt;
            if(target_)study_.direction=target_->axis;
            if(!study_.direction&&std::ranges::any_of(study_.terms,[](const auto& t){return t.source=="distance";}))
                study_.direction=original_direction_;
            chains_.clear();routes_->clear();
            if(target_){
                const auto v=target_->axis;
                value_->setText(QStringLiteral("%1 mm    →   (%2, %3, %4)").arg(number(target_->value),number(v.x),number(v.y),number(v.z)));
                chains_=tol::chains(catalogue_,*refs_[0],*refs_[1],*target_,resolve_);
                for(size_t i=0;i<chains_.size();++i)
                    routes_->addItem(tr("Chain %1").arg(i+1));
                if(study_.terms.empty()&&!chains_.empty())study_.terms=chains_.front();
            }else value_->setText(refs_[0]&&refs_[1]?tr("Check references and direction"):tr("Manual chain"));
            routes_->setEnabled(!chains_.empty());
            rebuild();
        }
        extra_=refs_[2]&&refs_[3]?separation(*refs_[2],*refs_[3],study_.direction):std::nullopt;
        gap_->setText(extra_?number(extra_->value)+" mm":refs_[2]&&refs_[3]?tr("Check references and direction"):QString{});
        publish();
    }
    std::optional<Vec> original_direction_;
    void add_term(){
        Term t;
        if(source_->currentIndex()==1){
            if(!extra_){active_=refs_[2]?3:2;publish();return;}
            if(!study_.direction)study_.direction=extra_->axis;
            original_direction_=study_.direction;
            t.name=tr("Gap").toStdString();t.source="distance";t.nominal=extra_->value;
            t.supports={*refs_[2],*refs_[3]};
            refs_[2].reset();refs_[3].reset();extra_.reset();gap_->clear();
            eyes_[2]->setChecked(false);eyes_[3]->setChecked(false);
        }else if(source_->currentIndex()>=2)t=catalogue_.values.at(source_->currentIndex()-2).term;
        else t.name=(tr("Member")+" "+QString::number(study_.terms.size()+1)).toStdString();
        study_.terms.push_back(t);active_=-1;rebuild();
        rows_->setCurrentCell(rows_->rowCount()-1,t.source=="manual"?Name:Factor);rows_->scrollToBottom();
    }
    void rebuild(){
        QSignalBlocker guard(rows_);
        rows_->setRowCount(0);hovered_=-1;
        const auto n=study_.terms.size();
        lengths_.assign(n,{});inspected_.assign(n,false);missing_.assign(n,false);
        for(int i=0;i<int(n);++i){
            auto& t=study_.terms[i];
            rows_->insertRow(i);
            bool bound=false;
            QString origin;
            if(t.source=="dimension"){
                auto it=std::ranges::find_if(catalogue_.values,[&](const auto& d){return same_size(t,d.term);});
                if(it==catalogue_.values.end())missing_[i]=true;
                else{
                    t.nominal=it->term.nominal;t.lower=it->term.lower;t.upper=it->term.upper;
                    t.name=it->term.name;bound=true;
                    origin=it->source=="individual"?tr("Individual tolerance"):str(it->source);
                }
            }else if(t.source=="mate"){
                auto it=std::ranges::find_if(catalogue_.contacts,[&](const auto& x){return same_size(t,x);});
                if(it==catalogue_.contacts.end()||t.supports.size()!=2||
                   !(it->supports==t.supports||(it->supports[0]==t.supports[1]&&it->supports[1]==t.supports[0])))missing_[i]=true;
                else{
                    if(t.nominal!=it->nominal){t.lower=it->lower;t.upper=it->upper;}
                    t.nominal=it->nominal;bound=it->lower.has_value();
                }
            }
            if(t.supports.size()==2){
                lengths_[i]=separation(t.supports[0],t.supports[1],study_.direction);
                if(!lengths_[i])missing_[i]=true;
                else if(t.source=="distance")t.nominal=lengths_[i]->value;
                else if(std::abs(lengths_[i]->value-t.nominal*t.factor)>1.e-7)missing_[i]=true;
            }
            if(!missing_[i]&&(lengths_[i]||t.source=="dimension")){
                auto* eye=ui::build_reference_inspection_button(false,false,[this,i](bool on){inspected_[i]=on;publish();});
                rows_->setCellWidget(i,Eye,ui::centered_cell_widget(eye));
            }
            const auto put=[&](int col,QString v,bool edit=false){
                auto* item=new QTableWidgetItem(v);
                if(!edit)item->setFlags(item->flags()&~Qt::ItemIsEditable);
                if(missing_[i])item->setForeground(QColor("#e25748"));
                rows_->setItem(i,col,item);return item;
            };
            put(Name,str(t.name),t.source=="manual"||t.source=="distance")->setToolTip(missing_[i]?tr("Check references and direction"):origin);
            put(Factor,cell(t.factor),t.supports.empty()||t.source=="distance");
            put(Nominal,cell(t.nominal),t.source=="manual");
            put(Lower,cell(t.lower),!bound);put(Upper,cell(t.upper),!bound);
            put(Mean,cell(t.mean),true);put(Sigma,cell(t.sigma),true);
            auto* law=new QComboBox;law->addItems({tr("Normal"),tr("Uniform")});law->setCurrentIndex(t.uniform);
            rows_->setCellWidget(i,Law,law);
            connect(law,&QComboBox::currentIndexChanged,this,[this,i](int index){study_.terms[i].uniform=index!=0;calculate();});
            put(Worst,{});put(Variance,{});
        }
        calculate();publish();
    }
    void cancel_simulation(){
        if(job_)job_->canceled=true;
        job_.reset();poll_.stop();run_->setText(QStringLiteral("Monte Carlo"));simulation_->clear();
    }
    void calculate(){
        QSignalBlocker guard(rows_);
        cancel_simulation();
        bool correct=true;
        const auto read=[&](QString text)->Optional{
            if(text.trimmed().isEmpty())return {};
            bool ok=false;auto n=text.trimmed().replace(',', '.').toDouble(&ok);
            if(!ok||!std::isfinite(n)){correct=false;return {};}
            return n;
        };
        study_.name=name_->text().trimmed().toStdString();
        study_.required_min=read(low_->text());study_.required_max=read(high_->text());
        if(study_.required_min&&study_.required_max&&*study_.required_min>*study_.required_max)correct=false;
        study_.references.clear();
        if(refs_[0]&&refs_[1])study_.references={*refs_[0],*refs_[1]};
        for(int i=0;i<rows_->rowCount();++i){
            auto& t=study_.terms[i];
            const auto num=[&](int col){return read(rows_->item(i,col)->text());};
            t.name=rows_->item(i,Name)->text().trimmed().toStdString();
            auto factor=num(Factor),nominal=num(Nominal);t.lower=num(Lower);t.upper=num(Upper);t.mean=num(Mean);t.sigma=num(Sigma);
            if(!factor||!*factor||!nominal||t.name.empty()||bool(t.lower)!=bool(t.upper)||
                (t.lower&&t.upper&&*t.lower>*t.upper)||(t.sigma&&*t.sigma<0))correct=false;
            t.nominal=nominal.value_or(0.);t.factor=factor.value_or(0.);
        }
        result_=tol::evaluate(study_.terms);
        const bool broken=((refs_[0]||refs_[1])&&!target_)||std::ranges::find(missing_,true)!=missing_.end();
        const bool mismatch=target_&&std::abs(result_.nominal-target_->value)>1.e-7;
        valid_=correct&&!broken&&!mismatch&&!study_.terms.empty()&&!study_.name.empty();
        QString text;
        if(!correct||study_.name.empty())text=tr("Invalid tolerance analysis.");
        else if(broken)text=tr("Check references and direction");
        else if(study_.terms.empty())text=tr("Add a dimension or a gap");
        else if(mismatch)text=tr("Chain %1 mm ≠ geometry %2 mm").arg(number(result_.nominal),number(target_->value));
        else text=summary_text(study_,result_);
        results_->setText(text);
        results_->setStyleSheet(!valid_||!result_.complete?"color:#e49632":status(study_,result_.min,result_.max)==tr("Fail")?
                                "color:#e65a4a":status(study_,result_.min,result_.max)==tr("Pass")?"color:#32a852":"");
        run_->setEnabled(valid_&&result_.complete);pdf_->setEnabled(valid_&&result_.complete);
        for(int i=0;i<rows_->rowCount();++i){
            const auto share=[&](const auto& values){return valid_&&result_.complete?QString::number(values.at(i),'f',1):QString{};};
            rows_->item(i,Worst)->setText(share(result_.influence));rows_->item(i,Variance)->setText(share(result_.variance));
        }
    }
    void simulate(){
        if(job_){cancel_simulation();return;}
        if(!valid_||!result_.complete)return;
        job_=std::make_shared<SimulationWork>();run_->setText(tr("Zrušit"));simulation_->setText(QStringLiteral("…"));
        QThreadPool::globalInstance()->start([job=job_,r=result_,lo=study_.required_min,hi=study_.required_max,
                                             n=count_->value(),seed=seed_->value()]{
            try{job->result=tol::simulate(r,lo,hi,n,seed,[&]{return job->canceled.load();});}
            catch(...){job->result={};}
            job->done=true;
        });
        poll_.start(60);
    }
    void finished_simulation(){
        if(!job_||!job_->done)return;
        auto s=job_->result;cancel_simulation();
        if(!s.trials){simulation_->setText(tr("Invalid tolerance analysis."));return;}
        QString bars;const auto peak=*std::ranges::max_element(s.bins);
        for(auto n:s.bins)bars+=QChar(0x2581+int(n*7/peak));
        const auto pct=[&](size_t n){return QString::number(100.*n/s.trials,'f',3)+" %";};
        simulation_->setText(bars+"   "+span_text(s.min,s.max)+"    "+tr("Interference")+" "+pct(s.interference)+
           (study_.required_min||study_.required_max?"    "+tr("Fail")+" "+pct(s.failed):QString{}));
    }
    void export_pdf(){
        auto file=QFileDialog::getSaveFileName(this,tr("Tolerance analysis"),QStringLiteral("tolerance.pdf"),QStringLiteral("PDF (*.pdf)"));
        if(file.isEmpty())return;
        if(!file.endsWith(".pdf",Qt::CaseInsensitive))file+=".pdf";
        if(!report(file))show_submission_error(tr("PDF export failed."));
    }
    bool submit()override{
        calculate();
        if(!valid_){show_submission_error(results_->text());return false;}
        try{save_(study_);return true;}
        catch(const std::exception&){show_submission_error(tr("Invalid tolerance analysis."));return false;}
    }
    bool eventFilter(QObject* sender,QEvent* event)override{
        if(rows_&&sender==rows_->viewport()&&event->type()==QEvent::Leave){hovered_=-1;publish();}
        return PropertiesSubWindow::eventFilter(sender,event);
    }
public:
    ToleranceDialog(Study initial,tol::Catalogue catalogue,tol::Resolve resolve,std::function<QString(const Ref&)> label,
                    std::function<void(Study)> save,QWidget* parent)
        :PropertiesSubWindow(tr("Tolerance analysis"),parent),study_(std::move(initial)),catalogue_(std::move(catalogue)),
         resolve_(std::move(resolve)),label_(std::move(label)),save_(std::move(save)){
        setAttribute(Qt::WA_DeleteOnClose);setObjectName("toleranceDialog");set_initial_size({935,590});
        auto* head=line();name_=field(head,tr("Name"),str(study_.name));name_->setObjectName("toleranceName");
        low_=field(head,tr("Min (mm)"),cell(study_.required_min));high_=field(head,tr("Max (mm)"),cell(study_.required_max));
        references_=new QTableWidget(4,4);references_->setObjectName("toleranceReferences");
        auto* table=references_;
        table->verticalHeader()->hide();table->horizontalHeader()->hide();
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setSelectionMode(QAbstractItemView::NoSelection);
        ui::install_reference_cell_delegate(table);table->horizontalHeader()->setMinimumSectionSize(22);
        table->setColumnWidth(0,28);table->setColumnWidth(1,32);table->setColumnWidth(3,34);
        table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);table->verticalHeader()->setDefaultSectionSize(29);
        for(int i=0;i<4;++i)add_input(i);
        table->setFixedHeight(62);
        connect(table,&QTableWidget::cellClicked,this,[this](int row,int col){if(col==2){active_=row;publish();}});
        content_layout()->addWidget(table);
        auto* info=line();info->addWidget(value_=new QLabel,1);
        auto* reverse=new QPushButton(QStringLiteral("⇄"));reverse->setToolTip(tr("Reverse direction"));info->addWidget(reverse);
        connect(reverse,&QPushButton::clicked,this,[this]{
            if(!target_)return;
            study_.direction=kernel::dimension_scale(target_->axis,-1.);
            for(auto& t:study_.terms)if(t.source!="distance")t.factor=-t.factor;
            changed_pair(0,true);
        });
        routes_=new QComboBox;info->addWidget(routes_);
        connect(routes_,&QComboBox::activated,this,[this](int i){
            if(i>=0){study_.terms=chains_.at(i);rebuild();}
        });
        auto* inputs=line();source_=new QComboBox;source_->setObjectName("toleranceSource");inputs->addWidget(source_,1);
        source_->addItems({tr("Manual"),tr("Gap")});
        for(const auto& d:catalogue_.values)source_->addItem(str(d.term.name)+"  ·  "+number(d.term.nominal)+" mm");
        inputs->addWidget(gap_=new QLabel);
        add_=new QPushButton(tr("Add"));add_->setObjectName("addToleranceTerm");inputs->addWidget(add_);
        remove_=new QPushButton(tr("Odstranit"));remove_->setObjectName("removeToleranceTerm");inputs->addWidget(remove_);
        const auto pair_visible=[this](int i){
            for(int r:{2,3})references_->setRowHidden(r,i!=1);
            references_->setFixedHeight(i==1?120:62);gap_->setVisible(i==1);
            if(i==1)active_=2;else if(active_>=2)active_=-1;
            publish();
        };
        connect(source_,&QComboBox::currentIndexChanged,this,pair_visible);
        connect(add_,&QPushButton::clicked,this,[this]{add_term();});
        connect(remove_,&QPushButton::clicked,this,[this]{
            const int i=rows_->currentRow();if(i<0)return;
            study_.terms.erase(study_.terms.begin()+i);rebuild();
            if(rows_->rowCount())rows_->setCurrentCell(std::min(i,rows_->rowCount()-1),Name);
        });
        rows_=new QTableWidget(0,Columns);rows_->setObjectName("toleranceTerms");
        rows_->setHorizontalHeaderLabels({{},tr("Member"),QStringLiteral("×"),tr("Nominal"),tr("Lower"),tr("Upper"),
            QStringLiteral("μ"),QStringLiteral("σ"),tr("Distribution"),QStringLiteral("WC %"),QStringLiteral("σ² %")});
        rows_->horizontalHeader()->setDefaultSectionSize(74);rows_->horizontalHeader()->setMinimumSectionSize(26);
        rows_->setColumnWidth(Eye,32);rows_->setColumnWidth(Factor,44);rows_->setColumnWidth(Law,110);
        rows_->horizontalHeader()->setSectionResizeMode(Name,QHeaderView::Stretch);
        rows_->setMinimumHeight(108);rows_->setMouseTracking(true);rows_->viewport()->installEventFilter(this);
        rows_->setEditTriggers(QAbstractItemView::AllEditTriggers);rows_->setSelectionMode(QAbstractItemView::SingleSelection);
        content_layout()->addWidget(rows_,1);
        connect(rows_,&QTableWidget::cellEntered,this,[this](int r,int){if(hovered_!=r){hovered_=r;publish();}});
        connect(rows_,&QTableWidget::cellChanged,this,[this]{calculate();});
        connect(rows_,&QTableWidget::currentCellChanged,this,[this](int i){remove_->setEnabled(i>=0);});
        remove_->setEnabled(false);
        for(auto* edit:{name_,low_,high_})connect(edit,&QLineEdit::textChanged,this,[this]{calculate();});
        auto* note=new QLabel(tr("mm · Signed deviations. Default μ at midpoint, σ = width / 6 for independent normal inputs."));
        note->setWordWrap(true);content_layout()->addWidget(note);
        results_=new QLabel;results_->setWordWrap(true);results_->setObjectName("toleranceResult");content_layout()->addWidget(results_);
        auto* actions=line();
        const auto spin=[&](QString title,int v){
            actions->addWidget(new QLabel(title));auto* box=new QSpinBox;box->setRange(1,10000000);box->setValue(v);
            connect(box,&QSpinBox::valueChanged,this,[this]{cancel_simulation();});
            actions->addWidget(box);return box;
        };
        count_=spin(QStringLiteral("N"),100000);seed_=spin(tr("Seed"),42);
        run_=new QPushButton;actions->addWidget(run_);actions->addStretch();
        pdf_=new QPushButton(QStringLiteral("PDF…"));actions->addWidget(pdf_);
        simulation_=new QLabel;simulation_->setWordWrap(true);content_layout()->addWidget(simulation_);
        connect(pdf_,&QPushButton::clicked,this,[this]{export_pdf();});
        connect(run_,&QPushButton::clicked,this,[this]{simulate();});
        connect(&poll_,&QTimer::timeout,this,[this]{finished_simulation();});
        original_direction_=study_.direction;
        for(size_t i=0;i<study_.references.size();++i)refs_[i]=study_.references[i];
        active_=refs_[0]?(refs_[1]?-1:1):0;pair_visible(0);changed_pair(0,true);
    }
    ~ToleranceDialog()override{if(job_)job_->canceled=true;}
    void on_changed(std::function<void()> changed){changed_=std::move(changed);publish();}
    bool entering()const{return active_>=0;}
    void end_entry(){active_=-1;publish();}
    void select_reference(const Ref& r){
        if(!entering())return;
        const int row=active_;
        refs_[row]=r;active_=refs_[row^1]?-1:row^1;
        changed_pair(row/2);
    }
    bool report(const QString& path)const{
        if(!valid_||!result_.complete)return false;
        QSaveFile file(path);if(!file.open(QIODevice::WriteOnly))return false;
        {
            QPdfWriter pdf(&file);pdf.setTitle(str(study_.name));pdf.setResolution(144);
            pdf.setPageOrientation(QPageLayout::Landscape);
            QString html="<style>body{font-family:sans-serif;font-size:10pt;color:#132f43} th{background:#dceff5} h2{color:#147794}</style>"
                         "<h2>ZIMA-CAD · "+tr("Tolerance analysis")+"</h2><h1>"+str(study_.name).toHtmlEscaped()+"</h1>";
            for(const auto& r:study_.references)html+=label_(r).toHtmlEscaped()+"<br>";
            html+="<p>"+value_->text().toHtmlEscaped()+"</p><p>"+tr("Min (mm)")+"  "+low_->text().toHtmlEscaped()+
                  " &nbsp; "+tr("Max (mm)")+"  "+high_->text().toHtmlEscaped()+"</p>";
            html+="<h3>"+results_->text().toHtmlEscaped()+"</h3><table width='100%' cellpadding='4' border='1' cellspacing='0'><thead><tr>";
            for(int j=Name;j<Columns;++j)html+="<th>"+rows_->horizontalHeaderItem(j)->text().toHtmlEscaped()+"</th>";
            html+="</tr></thead>";
            for(int i=0;i<rows_->rowCount();++i){
                html+="<tr>";
                for(int j=Name;j<Columns;++j){
                    auto text=j==Law?static_cast<QComboBox*>(rows_->cellWidget(i,j))->currentText():rows_->item(i,j)->text();
                    html+="<td>"+text.toHtmlEscaped()+"</td>";
                }
                html+="</tr>";
            }
            html+="</table><p>"+tr("mm · Signed deviations. Default μ at midpoint, σ = width / 6 for independent normal inputs.")+"</p>";
            if(!job_&&!simulation_->text().isEmpty())html+=(QStringLiteral("<p>Monte Carlo · N = %1 · ")+tr("Seed")+" = %2<br>%3</p>")
                .arg(count_->value()).arg(seed_->value()).arg(simulation_->text().toHtmlEscaped());
            QTextDocument doc;doc.setHtml(html);doc.print(&pdf);
        }
        return file.size()>0&&file.commit();
    }
    void display(viewer::MeshView& view)const{
        std::set<viewer::EdgeKey> wires;std::vector<viewer::ViewerCandidate> faces;
        std::vector<kernel::ViewerEdge> edges;std::vector<Vec> points;
        std::vector<std::pair<Vec,std::string>> labels;
        const auto inspect=[&](const Ref& r){
            if(r.kind==kernel::MeasurementKind::Face||r.kind==kernel::MeasurementKind::Plane)
                faces.push_back({viewer::CandidateKind::Face,0,0,r.owner_id,r.semantic_key,r.instance_path,viewer::CandidateGeometry::OriginalReference});
            else wires.insert({r.owner_id,r.semantic_key,r.instance_path});
        };
        const auto mark=[&](const tol::Distance& d,bool gap){
            using namespace kernel;
            const auto segment=[&](Vec a,Vec b){
                ViewerEdge edge;edge.points={a,b};edge.overlay=true;edge.color=gap?"#ef4444":"#00bbef";edges.push_back(std::move(edge));
            };
            const auto tangent=dimension_unit(dimension_cross(d.axis,std::abs(d.axis.z)<.9?Vec{0,0,1}:Vec{1,0,0}));
            const auto side=dimension_scale(tangent,std::clamp(std::abs(d.value)*.05,.75,5.));
            segment(dimension_sub(d.first,side),dimension_add(d.first,side));
            const bool touch=std::abs(d.value)<1.e-7;
            if(touch)segment(dimension_sub(d.first,d.axis),dimension_add(d.first,d.axis));
            else{
                segment(d.first,d.second);segment(dimension_sub(d.second,side),dimension_add(d.second,side));
            }
            points.push_back(d.first);if(!touch)points.push_back(d.second);
            auto caption=gap?(touch?tr("Contact"):d.value<0?tr("Interference"):tr("Gap")):QString{};
            labels.emplace_back(dimension_add(dimension_scale(dimension_add(d.first,d.second),.5),side),
                (caption+"  "+(d.value>1.e-7?"+":"")+number(touch?0.:d.value)+" mm").toStdString());
        };
        for(int i=0;i<4;++i)if(eyes_[i]->isChecked()&&refs_[i]&&(i<2||source_->currentIndex()==1))inspect(*refs_[i]);
        if(target_)mark(*target_,true);
        if(extra_&&source_->currentIndex()==1)mark(*extra_,true);
        for(int i=0;i<int(inspected_.size());++i)if((inspected_[i]||hovered_==i)&&!missing_[i]){
            auto& t=study_.terms[i];
            for(const auto& r:t.supports)inspect(r);
            if(lengths_[i])mark(*lengths_[i],t.source=="distance"||t.source=="mate");
            if(t.source=="dimension")for(const auto& e:view.mesh().original_references.edges)
                if(e.reference.instance_path==t.path&&(!t.path.empty()||e.reference.owner_id==t.owner))
                    wires.insert(viewer::edge_key(e.reference));
        }
        view.set_inspected_faces(std::move(faces));view.set_constraint_reference_highlights({},std::move(wires));
        view.set_transient_edges(std::move(edges));view.set_transient_points(std::move(points));view.set_transient_labels(std::move(labels));
    }
};

void AssemblyWorkspaceWindow::show_tolerance(const std::string& key,const std::string& measurement){
    if(tolerance_dialog_){tolerance_dialog_->raise();return;}
    if(properties_dialog_||tree_edit_dialog_||!section_dialog_.isNull()||!active_sketch_id_.empty())return;
    const auto id=workspace_.displayed_document_id();
    if(!writable(workspace_,id)){state_->setText(tr("Activate the displayed model before changing saved measurements."));return;}
    const auto& all=studies(workspace_,id);Study draft;
    if(!key.empty()){
        const auto it=std::ranges::find(all,key,&Study::id);
        if(it==all.end()||it->suppressed)return;
        draft=*it;
    }else{
        draft.id=kernel::make_stable_id();
        draft.name=(tr("Tolerance analysis")+" "+QString::number(all.size()+1)).toStdString();
        if(!measurement.empty()){
            const auto* part=workspace_.open_part(id);
            const auto& items=part?part->session.document().measurements:workspace_.open_assembly(id)->session.document().measurements;
            const auto it=std::ranges::find(items,measurement,&kernel::SavedMeasurement::id);
            if(it==items.end())return;
            draft.references=it->references;
        }
    }
    cancel_sketch_segment();
    ToleranceDialog* dialog;
    try{
        dialog=new ToleranceDialog(draft,tol::catalogue(workspace_,id),
            [this](const Ref& ref){return resolve_measurement(ref);},
            [this](const Ref& ref){return measurement_label(ref);},
            [this,id,initial=stamp(workspace_,id)](Study saved){
                if(!writable(workspace_,id)||stamp(workspace_,id)!=initial)throw std::invalid_argument("Invalid tolerance analysis.");
                auto updated=studies(workspace_,id);
                auto it=std::ranges::find(updated,saved.id,&Study::id);
                if(it==updated.end())updated.push_back(saved);else *it=saved;
                save_studies(workspace_,id,std::move(updated));
            },this);
    }catch(const std::exception&){state_->setText(tr("Invalid tolerance analysis."));return;}
    tolerance_dialog_=dialog;properties_dialog_=dialog;
    viewer_->clear_selection();tree_->clearSelection();tree_->setProperty("commandSelectionActive",true);
    viewer_->set_dimension_layout_editable(false);
    viewer_->set_selection_contract({viewer::CandidateKind::Vertex,viewer::CandidateKind::SketchPoint,
                                    viewer::CandidateKind::Face,viewer::CandidateKind::Plane});
    viewer_->set_candidate_filter([this](const auto& candidate){
        return tolerance_dialog_&&tolerance_dialog_->entering()&&viewer::measurement_reference(candidate).has_value();
    });
    dialog->on_changed([this,dialog]{if(tolerance_dialog_==dialog)dialog->display(*viewer_);});
    connect(dialog,&QDialog::finished,this,[this,dialog]{
        if(tolerance_dialog_!=dialog)return;
        tolerance_dialog_=nullptr;if(properties_dialog_==dialog)properties_dialog_=nullptr;
        tree_->setProperty("commandSelectionActive",false);
        viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
        viewer_->set_inspected_faces({});viewer_->set_constraint_reference_highlights({},{});
        viewer_->set_transient_edges({});viewer_->set_transient_points({});viewer_->set_transient_labels({});
        viewer_->clear_selection();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();
    });
    dialog->show();
}
bool AssemblyWorkspaceWindow::accept_tolerance(const viewer::ViewerCandidate& c){
    if(!tolerance_dialog_)return false;
    if(auto r=viewer::measurement_reference(c))tolerance_dialog_->select_reference(*r);
    return true;
}
bool AssemblyWorkspaceWindow::end_tolerance_entry(){
    if(!tolerance_dialog_)return false;
    tolerance_dialog_->end_entry();return true;
}
void AssemblyWorkspaceWindow::append_tolerance_rows(QTreeWidgetItem* parent){
    const auto id=workspace_.displayed_document_id();
    if(!parent||(!workspace_.open_part(id)&&!workspace_.open_assembly(id)))return;
    for(const auto& s:studies(workspace_,id)){
        auto* item=new QTreeWidgetItem(parent,QStringList{str(s.name)});
        item->setData(0,Qt::UserRole,str(s.id));item->setData(0,Qt::UserRole+3,"tolerance-study");
        item->setIcon(0,resource_icon("tolerance-analysis"));item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);
        const bool linked=!s.references.empty()||std::ranges::any_of(s.terms,[](auto& t){return !t.supports.empty()||t.source=="dimension";});
        const auto r=tol::evaluate(s.terms);
        item->setToolTip(0,s.suppressed?tr("Suppressed"):linked?tr("Open to update references"):summary_text(s,r));
        if(s.suppressed||linked)item->setForeground(0,QColor("#9098a0"));
        else if(!r.complete)item->setForeground(0,QColor("#eb9d35"));
        else if(auto test=status(s,r.min,r.max);!test.isEmpty())item->setForeground(0,QColor(test==tr("Fail")?"#e25748":"#42b870"));
    }
}
bool AssemblyWorkspaceWindow::tolerance_menu(QTreeWidgetItem* item,const QPoint& position){
    if(!item||item->data(0,Qt::UserRole+3)!="tolerance-study")return false;
    auto id=workspace_.displayed_document_id();
    if(properties_dialog_||!writable(workspace_,id))return true;
    auto key=item->data(0,Qt::UserRole).toString().toStdString();
    auto entries=studies(workspace_,id);
    auto it=std::ranges::find(entries,key,&Study::id);if(it==entries.end())return true;
    auto initial=stamp(workspace_,id);
    QMenu menu(this);
    auto* edit=menu.addAction(resource_icon("properties"),tr("Vlastnosti…"));edit->setEnabled(!it->suppressed);
    auto* duplicate=menu.addAction(tr("Copy study"));
    auto* toggle=menu.addAction(it->suppressed?tr("Resume"):tr("Suppress"));
    auto* remove=menu.addAction(resource_icon("delete"),tr("Odstranit"));
    auto* chosen=exec_tree_menu(menu,item,position);
    if(!chosen||!writable(workspace_,id)||initial!=stamp(workspace_,id))return true;
    if(chosen==edit){show_tolerance(key);return true;}
    if(chosen==toggle)it->suppressed=!it->suppressed;
    if(chosen==remove)entries.erase(it);
    if(chosen==duplicate){
        auto copy=*it;copy.id=kernel::make_stable_id();copy.name+=" (2)";entries.push_back(std::move(copy));
    }
    save_studies(workspace_,id,std::move(entries));preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();return true;
}
int AssemblyWorkspaceWindow::verify_tolerance_ui(const std::filesystem::path& directory){
    const auto check=[](bool pass,int line){if(!pass)throw std::runtime_error(std::to_string(line));};
    try{
        std::filesystem::create_directories(directory);
        for(bool part:{true,false}){
            auto path=directory/(part?"STACK.prtz":"STACK.asmz");
            std::filesystem::copy_file(std::filesystem::path("config/templates")/(part?"START_PART_mm.prtz":"START_ASSEMBLY_mm.asmz"),
                                      path,std::filesystem::copy_options::overwrite_existing);
            check(open_document_path(QString::fromStdWString(path.wstring())),__LINE__);
            QApplication::processEvents();
            const auto id=workspace_.displayed_document_id();
            if(part)check(workspace_.open_part(id)->session.document().manufacturing_tolerance.grade=="m",__LINE__);
            else check(workspace_.open_assembly(id)->session.document().manufacturing_tolerance.grade=="m",__LINE__);
            const auto before=stamp(workspace_,id);
            auto* action=findChild<QAction*>("toleranceAnalysisAction");check(action&&action->isEnabled(),__LINE__);action->trigger();
            QApplication::processEvents();auto* d=tolerance_dialog_.data();check(d,__LINE__);
            auto* add=d->findChild<QPushButton*>("addToleranceTerm");
            auto* table=d->findChild<QTableWidget*>("toleranceTerms");
            for(int i=0;i<4;++i)add->click();
            d->findChild<QPushButton*>("removeToleranceTerm")->click();
            check(table->rowCount()==3,__LINE__);
            for(int i=0;i<3;++i){
                table->item(i,2)->setText(i?"-1":"1");table->item(i,3)->setText(i==0?"50":i==1?"30":"19,8");
                table->item(i,4)->setText(i==0?"-0.10":i==1?"-0.05":"-0.08");
                table->item(i,5)->setText(i==0?"0.10":i==1?"0.05":"0.08");
            }
            check(d->report(QString::fromStdWString((directory/(part?"part.pdf":"assembly.pdf")).wstring())),__LINE__);
            const auto ok=[](auto* dialog){dialog->template findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();};
            ok(d);QApplication::processEvents();
            check(!tolerance_dialog_&&studies(workspace_,id).size()==1&&before!=stamp(workspace_,id),__LINE__);
            auto saved=studies(workspace_,id).front();
            check(std::abs(tol::evaluate(saved.terms).min+.03)<1.e-9,__LINE__);
            auto after=stamp(workspace_,id);show_tolerance(saved.id);ok(tolerance_dialog_.data());
            check(stamp(workspace_,id)==after,__LINE__);
            show_tolerance(saved.id);tolerance_dialog_->findChild<QPushButton*>("addToleranceTerm")->click();
            tolerance_dialog_->reject();check(stamp(workspace_,id)==after,__LINE__);
            qInfo("Tolerance dialog PASS: %s",part?"Part":"Assembly");
        }
        return verify_explosion_ui(directory);
    }catch(const std::exception& e){qWarning("Tolerance dialog failed: %s",e.what());return 1;}
}
}
