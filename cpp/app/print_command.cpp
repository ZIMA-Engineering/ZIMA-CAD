#include "print_command.hpp"
#include "print_view.hpp"
#include <QLocale>
#include <cmath>
#include "playback_controls.hpp"
#include "file_dialog.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/calculated_body_source.hpp>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QThreadPool>
#include <QTimer>
#include <algorithm>
#include <array>
#include <ostream>

namespace zima::app {
namespace {
using namespace cam::printing;

// Stream into the atomic replacement file without a second copy of the job.
class OutputBuffer final : public std::streambuf {
    QSaveFile& file_;
    std::array<char,65536> data_;
    int sync()override{
        const auto n=pptr()-pbase();
        if(n&&file_.write(pbase(),n)!=n)return -1;
        setp(data_.data(),data_.data()+data_.size());return 0;
    }
    int_type overflow(int_type ch)override{
        if(sync()!=0)return traits_type::eof();
        if(!traits_type::eq_int_type(ch,traits_type::eof()))sputc(traits_type::to_char_type(ch));
        return traits_type::not_eof(ch);
    }
public:
    explicit OutputBuffer(QSaveFile& file):file_(file){setp(data_.data(),data_.data()+data_.size());}
};
class PrintDialog final : public ui::PropertiesSubWindow, private PlaybackControls {
    QComboBox *source_,*up_,*speed_;
    QSpinBox *fill_,*layer_;
    QDoubleSpinBox* height_;
    QCheckBox *supports_,*machine_;
    QPushButton *calculate_,*save_;
    QLabel *status_,*result_;
    PrintView* view_;
    std::function<bool()> current_;
    std::vector<kernel::BodySnapshot> bodies_;
    std::shared_ptr<const Job> job_;
    std::stop_source stop_source_;
    QTimer timer_;
    QElapsedTimer clock_;
    double seconds_{};
    bool busy_{};

    bool submit()override{return true;}
    void invalidate(){
        stop_source_.request_stop();timer_.stop();
        busy_=false;job_.reset();view_->set_job({});
        const bool available=!bodies_.empty()&&current_();
        calculate_->setEnabled(available);
        save_->setEnabled(false);layer_->setEnabled(false);
        play_->setEnabled(false);pause_->setEnabled(false);stop_->setEnabled(false);
        timeline_->setEnabled(false);time_->clear();result_->clear();
        const QSignalBlocker blocker(timeline_);timeline_->setValue(0);
        const QSignalBlocker layerBlock(layer_);layer_->setRange(0,0);layer_->setSuffix({});
        status_->setText(available?QString():tr("Regenerate a solid body first."));
    }
    void seek(double at){
        if(!job_)return;
        if(!current_()){invalidate();return;}
        const auto& path=job_->timeline;
        const double duration=path.duration();
        seconds_=std::clamp(at,0.,duration);
        if(seconds_>=duration)timer_.stop();
        auto sample=path.at(seconds_);
        view_->seek(sample);
        const QSignalBlocker block(layer_);
        layer_->setValue(int(sample.layer+1));
        show_playback(timer_.isActive(),seconds_/duration,duration);
        const auto number=[&](double v){return locale().toString(v,'f',2);};
        result_->setText(QStringLiteral("X %1   Y %2   Z %3   mm\n").arg(
            number(sample.tip.x),number(sample.tip.y),number(sample.tip.z))+
            tr("Part %1 cm³ · Supports %2 cm³").arg(number(sample.deposited.part_mm3/1000),
                number(sample.deposited.support_mm3/1000)));
    }
    void completed(std::shared_ptr<const Job> job,Issue issue){
        busy_=false;
        if(!current_()){invalidate();return;}
        calculate_->setEnabled(true);
        if(!job){
            switch(issue){
            case Issue::Envelope:status_->setText(tr("The body exceeds the print volume."));break;
            case Issue::Geometry:status_->setText(tr("Regenerate a solid body first."));break;
            case Issue::Limit:status_->setText(tr("Too many print moves. Increase the layer height or reduce infill."));break;
            case Issue::TooThin:status_->setText(tr("A layer is too thin for this nozzle."));break;
            default:status_->setText(tr("Could not slice this body."));break;
            }
            return;
        }
        job_=std::move(job);view_->set_job(job_);
        calculate_->setEnabled(false);
        save_->setEnabled(!job_->unresolved_support);
        layer_->setEnabled(true);stop_->setEnabled(true);timeline_->setEnabled(true);
        {
            const QSignalBlocker block(layer_);
            layer_->setRange(1,int(job_->layer_count));
            layer_->setSuffix(QStringLiteral(" / ")+QString::number(job_->layer_count));
        }
        status_->setText(job_->unresolved_support?tr("Unsupported regions. Change orientation or enable supports before export."):QString());
        seek(job_->timeline.duration());
    }
    void calculate(){
        if(busy_||job_||source_->currentIndex()<0)return;
        if(!current_()){invalidate();return;}
        busy_=true;calculate_->setEnabled(false);
        status_->setText(tr("Slicing…"));
        const Settings settings{Up(up_->currentIndex()),height_->value(),fill_->value(),supports_->isChecked()};
        stop_source_=std::stop_source{};
        auto token=stop_source_.get_token();
        auto body=bodies_.at(source_->currentIndex());
        QThreadPool::globalInstance()->start([body,settings,token,dialog=QPointer<PrintDialog>(this)]{
            std::shared_ptr<const Job> result;
            auto issue=Issue::Section;
            try{result=std::make_shared<Job>(slice_body(body.get(),settings,token));}
            catch(const Failure& failure){issue=failure.issue;}
            catch(const std::exception&){issue=Issue::Section;}
            if(token.stop_requested())return;
            QMetaObject::invokeMethod(qApp,[dialog,result,issue,token]{
                if(dialog&&!token.stop_requested())dialog->completed(result,issue);
            },Qt::QueuedConnection);
        });
    }
    void save(){
        if(!job_||job_->unresolved_support)return;
        if(!current_()){invalidate();return;}
        timer_.stop();seek(seconds_);
        auto job=job_;
        const auto path=save_file(this,tr("Export G-code…"),QStringLiteral("ZC-Print-01.gcode"),
            QStringLiteral("G-code (*.gcode)"),QStringLiteral("gcode"));
        if(path.isEmpty()||job!=job_)return;
        if(!current_()){invalidate();return;}
        QSaveFile file(path);
        if(path.endsWith(".gcode",Qt::CaseInsensitive)&&file.open(QIODevice::WriteOnly)){
            try{
                OutputBuffer data(file);
                std::ostream output(&data);
                write_gcode(*job,output);
                output.flush();
                if(output&&file.commit()){
                    status_->setText(path);return;
                }
            }catch(const std::exception&){}
        }
        status_->setText(tr("Export selhal"));
    }
public:
    PrintDialog(QWidget* parent,const document::DocumentSession& session,std::function<bool()> current)
        :PropertiesSubWindow(tr("3D printing"),parent),current_(std::move(current)){
        setObjectName("printDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);
        auto* area=new QHBoxLayout;content_layout()->addLayout(area,1);
        auto* left=new QVBoxLayout;area->addLayout(left);
        auto* form=new QFormLayout;left->addLayout(form);
        source_=new QComboBox(this);source_->setObjectName("printBody");
        const auto& graph=session.document().body_history;
        for(const auto& id:graph.order()){
            auto* body=graph.find(id);
            if(body&&body->cursor!=body->entries.size())continue;
            const auto* snapshot=workspace::calculated_material_source(session,id);
            if(!snapshot)continue;
            bodies_.push_back(*snapshot);
            source_->addItem(QString::fromStdString(body?body->name:graph.find_boolean(id)->name));
            if(id==graph.active_body_id())source_->setCurrentIndex(source_->count()-1);
        }
        form->addRow(tr("Těleso"),source_);
        up_=new QComboBox(this);up_->setObjectName("printUp");
        up_->addItems({"+Z","−Z","+X","−X","+Y","−Y"});
        form->addRow(tr("Up direction"),up_);
        height_=new QDoubleSpinBox(this);height_->setRange(.1,.3);height_->setSingleStep(.05);
        height_->setValue(Settings{}.height);height_->setSuffix(" mm");height_->setObjectName("printHeight");
        form->addRow(tr("Layer height"),height_);
        fill_=new QSpinBox(this);fill_->setRange(1,100);fill_->setValue(Settings{}.fill_percent);
        fill_->setSuffix(" %");fill_->setObjectName("printFill");form->addRow(tr("Infill"),fill_);
        supports_=new QCheckBox(tr("Automatic supports"),this);supports_->setChecked(true);
        supports_->setObjectName("printSupports");left->addWidget(supports_);
        calculate_=new QPushButton(tr("Calculate"),this);calculate_->setObjectName("printCalculate");
        left->addWidget(calculate_);
        auto* profile=new QLabel(QStringLiteral("ZC Print 01   ·   160 × 112 × 100 mm\nPLA Ø1.75   ·   Ø0.4   ·   210 / 60 °C"),this);
        profile->setLayoutDirection(Qt::LeftToRight);profile->setTextFormat(Qt::PlainText);left->addWidget(profile);
        auto* note=new QLabel(tr("Virtual printer. Check the G-code against your machine before printing."),this);
        note->setWordWrap(true);left->addWidget(note);
        save_=new QPushButton(tr("Export G-code…"),this);save_->setObjectName("printSave");left->addWidget(save_);
        left->addStretch();
        result_=new QLabel(this);result_->setObjectName("printResult");result_->setWordWrap(true);
        left->addWidget(result_);
        auto* right=new QVBoxLayout;area->addLayout(right,1);
        view_=new PrintView(this);right->addWidget(view_,1);
        auto* controls=new QHBoxLayout;right->addLayout(controls);
        machine_=new QCheckBox(tr("Machine"),this);machine_->setChecked(true);
        machine_->setObjectName("printMachine");controls->addWidget(machine_);
        controls->addStretch();controls->addWidget(new QLabel(tr("Layer"),this));
        layer_=new QSpinBox(this);layer_->setKeyboardTracking(false);layer_->setObjectName("printLayer");
        controls->addWidget(layer_);
        controls->addWidget(new QLabel(tr("Speed"),this));
        speed_=new QComboBox(this);
        for(int speed:{1,10,60,180,600})speed_->addItem(QString::number(speed)+"×",speed);
        speed_->setCurrentIndex(3);controls->addWidget(speed_);
        add_playback(this,right,"print",true);
        status_=new QLabel(this);status_->setObjectName("printStatus");status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);content_layout()->addWidget(status_);
        connect(machine_,&QCheckBox::toggled,view_,&PrintView::show_machine);
        connect(layer_,&QSpinBox::valueChanged,this,[this](int n){
            if(!job_||n<1)return;
            timer_.stop();
            const auto& path=job_->timeline;
            seek(std::size_t(n)==job_->layer_count?path.duration():std::nextafter(path.layer_start(n),0.));
        });
        connect(timeline_,&QSlider::valueChanged,this,[this](int t){
            if(job_){timer_.stop();seek(job_->timeline.duration()*t/1000.);}
        });
        connect(play_,&QAction::triggered,this,[this]{
            if(!job_)return;
            clock_.start();timer_.start(33);seek(seconds_>=job_->timeline.duration()?0.:seconds_);
        });
        connect(pause_,&QAction::triggered,this,[this]{timer_.stop();seek(seconds_);});
        connect(stop_,&QAction::triggered,this,[this]{timer_.stop();seek(0);});
        connect(&timer_,&QTimer::timeout,this,[this]{seek(seconds_+clock_.restart()*.001*speed_->currentData().toInt());});
        connect(calculate_,&QPushButton::clicked,this,&PrintDialog::calculate);
        connect(save_,&QPushButton::clicked,this,&PrintDialog::save);
        for(auto* c:{source_,up_})connect(c,&QComboBox::currentIndexChanged,this,&PrintDialog::invalidate);
        connect(supports_,&QCheckBox::toggled,this,&PrintDialog::invalidate);
        connect(height_,&QDoubleSpinBox::valueChanged,this,&PrintDialog::invalidate);
        connect(fill_,&QSpinBox::valueChanged,this,&PrintDialog::invalidate);
        connect(this,&QDialog::finished,this,[this]{timer_.stop();stop_source_.request_stop();});
        invalidate();set_initial_size({1040,640});
    }
    ~PrintDialog()override{stop_source_.request_stop();}
};
}
QDialog* create_print_dialog(QWidget* parent,const document::DocumentSession& session,std::function<bool()> current){
    return new PrintDialog(parent,session,std::move(current));
}
} // namespace zima::app
