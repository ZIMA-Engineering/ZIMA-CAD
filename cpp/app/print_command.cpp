#include "print_command.hpp"
#include "print_view.hpp"
#include <QLocale>
#include <cmath>
#include "playback_controls.hpp"
#include "file_dialog.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/document/print_study.hpp>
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
    QComboBox* speed_;
    QSpinBox* layer_;
    QCheckBox* machine_;
    QPushButton* save_;
    bool supported_{};
    QLabel *status_,*result_;
    PrintView* view_;
    std::function<bool()> current_;
    std::shared_ptr<const Job> job_;
    QTimer timer_;
    QElapsedTimer clock_;
    double seconds_{};
    bool submit()override{return true;}
    void seek(double at){
        if(!job_)return;
        if(!current_()){reject();return;}
        const auto& path=job_->timeline;
        const double duration=path.duration();
        seconds_=std::clamp(at,0.,duration);
        if(seconds_>=duration)timer_.stop();
        auto sample=path.at(seconds_);
        if(!view_->seek(sample)){
            timer_.stop();
            status_->setText(tr("Check the machine model, drives and tracking points."));
            return;
        }
        const QSignalBlocker block(layer_);
        layer_->setValue(int(sample.layer+1));
        show_playback(timer_.isActive(),seconds_/duration,duration);
        const auto number=[&](double v){return locale().toString(v,'f',2);};
        result_->setText(QStringLiteral("X %1   Y %2   Z %3   mm\n").arg(
            number(sample.tip.x),number(sample.tip.y),number(sample.tip.z))+
            tr("Part %1 cm³ · Supports %2 cm³").arg(number(sample.deposited.part_mm3/1000),
                number(sample.deposited.support_mm3/1000)));
    }
    void save(){
        if(!supported_||!job_||job_->unresolved_support)return;
        if(!current_()){reject();return;}
        timer_.stop();seek(seconds_);
        auto job=job_;
        const auto path=save_file(this,tr("Export G-code…"),QStringLiteral("ZC-Print-01.gcode"),
            QStringLiteral("G-code (*.gcode)"),QStringLiteral("gcode"));
        if(path.isEmpty()||job!=job_)return;
        if(!current_()){reject();return;}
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
    PrintDialog(QWidget* parent,const document::PrintStudy& study,const document::PrintSimulation& sim,std::shared_ptr<const Job> job,std::function<bool()> current,std::shared_ptr<assembly::MachineMotion> motion,QString model)
        :PropertiesSubWindow(QString::fromStdString(study.name+" · "+sim.name),parent),current_(std::move(current)),job_(std::move(job)){
        setObjectName("printDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);
        auto* area=new QHBoxLayout;content_layout()->addLayout(area,1);
        auto* left=new QVBoxLayout;area->addLayout(left);
        supported_=!motion&&study.filament=="PLA";
        auto* profile=new QLabel((motion?model:QStringLiteral("ZC Print 01"))+QStringLiteral("\n160 × 112 × 100 mm   ·   Ø0.4 mm"),this);
        profile->setObjectName("printAssignedMachine");
        profile->setLayoutDirection(Qt::LeftToRight);profile->setTextFormat(Qt::PlainText);
        left->addWidget(profile);left->addSpacing(10);
        auto* settings=new QFormLayout;left->addLayout(settings);
        auto add_value=[&](const QString& name,const QString& value){
            auto* field=new QLabel(value,this);field->setTextFormat(Qt::PlainText);
            field->setLayoutDirection(Qt::LeftToRight);settings->addRow(name,field);
        };
        add_value(tr("Filament"),QString::fromStdString(study.filament)+" Ø1.75 mm");
        if(supported_)add_value(QStringLiteral("T"),QStringLiteral("210 / 60 °C"));
        add_value(tr("Layer height"),locale().toString(sim.height,'f',2)+" mm");
        add_value(tr("Infill"),QString::number(sim.fill_percent)+" %");
        add_value(tr("Print speed"),QString::number(sim.feed_percent)+" %");
        left->addSpacing(10);
        auto* note=new QLabel(motion?tr("Motion preview only. G-code export is unavailable for this machine."):tr("Virtual printer. Check the G-code against your machine before printing."),this);
        note->setWordWrap(true);note->setMaximumWidth(300);left->addWidget(note);
        save_=new QPushButton(tr("Export G-code…"),this);save_->setObjectName("printSave");left->addWidget(save_);
        left->addStretch();
        result_=new QLabel(this);result_->setObjectName("printResult");result_->setWordWrap(true);
        left->addWidget(result_);
        auto* right=new QVBoxLayout;area->addLayout(right,1);
        view_=new PrintView(this);view_->set_color(QColor(QString::fromStdString(study.color)));right->addWidget(view_,1);
        auto* controls=new QHBoxLayout;right->addLayout(controls);
        machine_=new QCheckBox(tr("Machine"),this);machine_->setChecked(true);
        machine_->setObjectName("printMachine");controls->addWidget(machine_);
        controls->addStretch();controls->addWidget(new QLabel(tr("Print layer"),this));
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
        connect(save_,&QPushButton::clicked,this,&PrintDialog::save);
        connect(this,&QDialog::finished,this,[this]{timer_.stop();});
        if(motion)view_->set_machine(motion);
        view_->set_job(job_);
        save_->setEnabled(supported_&&!job_->unresolved_support);
        stop_->setEnabled(true);timeline_->setEnabled(true);
        const QSignalBlocker block(layer_);
        layer_->setRange(1,int(job_->layer_count));
        layer_->setSuffix(QStringLiteral(" / ")+QString::number(job_->layer_count));
        if(!motion&&!supported_)status_->setText(tr("Only PLA is supported for G-code export."));
        else if(job_->unresolved_support)status_->setText(tr("Unsupported regions. Change orientation or enable supports before export."));
        seek(job_->timeline.duration());set_initial_size({1040,640});
    }
};
}
QDialog* create_print_dialog(QWidget* parent,const document::PrintStudy& study,const document::PrintSimulation& sim,std::shared_ptr<const Job> job,std::function<bool()> current,std::shared_ptr<assembly::MachineMotion> motion,QString model){
    return new PrintDialog(parent,study,sim,std::move(job),std::move(current),std::move(motion),std::move(model));
}
} // namespace zima::app
