#pragma once
#include "fem_load_snapshot.hpp"
#include "load_history_text.hpp"
#include "playback_controls.hpp"
#include "time_series_chart.hpp"
#include "wire_fem_results.hpp"
#include "wire_load_cycle.hpp"
#include <zima/ui/background_task.hpp>
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <map>

namespace zima::app {

// In-memory settings for one unchanged study. The file keeps the authored loads.
struct WireLoadSettings {
    int axis{-1};
    std::array<QString,2> points;
    std::optional<double> magnification;
    bool repeat{true},labels{};
};

class WireLoadPlayer final : public ui::PropertiesSubWindow, private PlaybackControls {
    using History=analysis::LoadHistory;
    using Groups=wire_results::ForceGroups;
    static QString input_number(double v){
        return QString::number(v,std::abs(v)>=1.e-6&&std::abs(v)<1.e12?'f':'g',QLocale::FloatingPointShortest);
    }
    const workspace::truss::Mesh& mesh_;
    workspace::truss::Definition loads_;
    std::vector<Groups> choices_;
    std::map<int,std::array<QString,2>> drafts_;
    const Groups* groups_{};
    std::optional<wire_results::LoadResponses> bases_;
    std::optional<History> a_,b_;
    const workspace::truss::FrameResult* frame_{};
    QComboBox* split_;
    std::array<QLineEdit*,2> fields_;
    QLabel *explanation_,*reading_;
    QCheckBox *repeat_,*labels_;
    QDoubleSpinBox* scale_;
    QPushButton* save_;
    TimeSeriesChart* chart_;
    double peak_{},fit_{},start_{};
    bool automatic_{},valid_{},repeat_requested_{};
    QTimer tick_;
    QElapsedTimer clock_;

    void pause(){
        tick_.stop();
        play_->setEnabled(valid_);pause_->setEnabled(false);
    }
    void show_at(double time){
        if(!valid_)return;
        const double a=*a_->evaluate(time),b=b_?*b_->evaluate(time):0.;
        groups_->apply(loads_,a,b);
        frame_=&bases_->evaluate(a,b);
        double uy=0,u=0;
        for(const auto& v:frame_->displacement_mm){
            uy=std::max(uy,std::abs(v[1]));
            u=std::max(u,std::hypot(v[0],v[1],v[2]));
        }
        chart_->time=time;
        chart_->update();
        show_playback(tick_.isActive(),time/chart_->duration,chart_->duration);
        reading_->setText(tr("Nodal maxima")+"    |Uy| = "+locale().toString(uy,'g',6)+" mm    |U| = "+locale().toString(u,'g',6)+" mm");
        if(preview)preview();
    }
    void invalidate(const QString& message){
        valid_=false;pause();stop_->setEnabled(false);timeline_->setEnabled(false);
        save_->setEnabled(false);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        chart_->lines.clear();chart_->error=message;chart_->update();
        reading_->clear();time_->clear();
        frame_=nullptr;
        if(preview)preview();
    }
    void update_program(){
        pause();
        if(!bases_)return;
        const bool pair=groups_->axis>=0;
        const auto parse=[](QLineEdit* field){
            return parse_load_history(field->text(),analysis::LoadAxis::Seconds,analysis::LoadQuantity::ForceN,false);
        };
        a_=parse(fields_[0]);b_=pair?parse(fields_[1]):std::nullopt;
        if(!a_||(pair&&!b_)||a_->knots().front().position!=0.||(b_&&b_->knots().front().position!=0.))
            return invalidate(tr("Start at 0 s. Enter increasing time=force pairs separated by semicolons."));
        auto& times=chart_->load_times;
        times.clear();
        for(const auto& k:a_->knots())times.push_back(k.position);
        if(b_)for(const auto& k:b_->knots())times.push_back(k.position);
        std::ranges::sort(times);
        times.erase(std::unique(times.begin(),times.end()),times.end());
        if(times.size()<2||times.size()>512||times.back()<.001||times.back()>86400.)
            return invalidate(tr("Use 2 to 512 distinct times over 0.001 to 86400 s."));
        chart_->duration=times.back();
        chart_->lines={{0,"A",{}}};
        if(pair)chart_->lines.push_back({1,"B",{}});
        // All signed responses are piecewise linear. Between successive knots
        // neither absolute stress nor any sampled displacement norm can peak higher.
        peak_=fit_=0;
        for(const auto t:times){
            const auto a=*a_->evaluate(t),b=b_?*b_->evaluate(t):0.;
            chart_->lines.front().y.push_back(a);
            if(pair)chart_->lines.back().y.push_back(b);
            const auto& result=bases_->evaluate(a,b);
            for(std::size_t i=0;i<result.axial_N.size();++i){
                const double stress=std::abs(result.axial_N[i]/loads_.sections[i].area_mm2);
                if(!std::isfinite(stress))return invalidate(tr("Invalid load history."));
                peak_=std::max(peak_,stress);
            }
            const auto f=wire_results::fit_scale(mesh_,result,0.);
            if(f>0&&(fit_==0||f<fit_))fit_=f;
        }
        if(!fit_)fit_=1.;
        if(automatic_){const QSignalBlocker block(scale_);scale_->setValue(fit_);}
        chart_->scale();
        valid_=true;play_->setEnabled(true);stop_->setEnabled(true);timeline_->setEnabled(true);
        repeat_->setEnabled(std::ranges::all_of(chart_->lines,[](const auto& line){return line.y.front()==line.y.back();}));
        repeat_->setChecked(repeat_->isEnabled()&&repeat_requested_);
        save_->setEnabled(chart_->duration>=.3&&chart_->duration<=30.);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(true);
        show_at(std::min(chart_->time,chart_->duration));
    }
    std::array<QString,2> points()const{return {fields_[0]->text(),fields_[1]->text()};}
    void change_groups(){
        pause();
        if(groups_)drafts_[groups_->axis]=points();
        groups_=&choices_.at(split_->currentIndex());
        const auto axis=groups_->axis;
        const bool pair=axis>=0;
        auto& draft=drafts_[axis];
        if(draft[0].isNull()){
            const auto a=groups_->totals[0],b=groups_->totals[1];
            draft=pair?std::array{QString("0=0; 1=%1; 2=%2; 3=0; 4=0").arg(input_number(a),input_number(a+b)),
                                  QString("0=0; 1=%1; 2=0; 3=%2; 4=0").arg(input_number(b),input_number(a+b))}:
                       std::array{QString("0=0; 1=%1; 2=0").arg(input_number(a)),QString{}};
        }
        for(int i=0;i<2;++i){
            const QSignalBlocker block(fields_[i]);
            fields_[i]->setText(draft[i]);
            fields_[i]->setEnabled(!i||pair);
        }
        const auto axisName=QString(QChar('X'+axis));
        explanation_->setText(pair?QString("A   %1 ≤ %2 mm      B   %1 > %2 mm").arg(axisName,locale().toString(groups_->split_mm,'g',8)):
                              tr("All loaded nodes"));
        frame_=nullptr;
        bases_.reset();
        try{
            bases_=ui::run_background_task([this]{return wire_results::LoadResponses(mesh_,loads_,*groups_);});
        }catch(const std::exception&){return invalidate(tr("Could not calculate the response to the selected forces."));}
        chart_->time=1.;
        update_program();
    }
public:
    std::function<void()> preview;
    std::function<void(const WireLoadSettings&)> commit;
    std::function<QString(double,const std::function<void(double)>&,const std::function<void(int,int)>&)> export_video;
    const auto* response()const{return frame_;}
    const auto& loads()const{return loads_;}
    double magnification()const{return scale_->value();}
    double peak_stress()const{return peak_;}
    double time()const{return chart_->time;}
    bool labels()const{return labels_->isChecked();}
    QString forces()const{
        const auto text=[&](double v){return locale().toString(v,'g',6)+" N";};
        auto label="A = "+text(*a_->evaluate(time()));
        if(b_)label+="   B = "+text(*b_->evaluate(time()));
        return label;
    }
    WireLoadPlayer(QWidget* owner,const workspace::truss::Mesh& mesh,const workspace::truss::Definition& data,
                   const WireLoadSettings& initial)
        :PropertiesSubWindow(tr("Load history"),owner),mesh_(mesh),loads_(data),automatic_(!initial.magnification){
        setObjectName("wireLoadPlayer");setAttribute(Qt::WA_DeleteOnClose);
        auto* body=content_layout();
        auto* form=new QFormLayout;
        split_=new QComboBox(this);split_->setObjectName("wireLoadSplit");
        for(int axis=-1;axis<3;++axis)if(auto g=Groups::make(mesh,data,axis)){
            choices_.push_back(std::move(*g));
            split_->addItem(axis<0?tr("All loaded nodes"):tr("Split along %1").arg(QChar('X'+axis)),axis);
        }
        if(!initial.points[0].isEmpty())drafts_[initial.axis]=initial.points;
        split_->setCurrentIndex(std::max(0,split_->findData(initial.axis)));
        form->addRow(tr("Force groups"),split_);
        explanation_=new QLabel(this);form->addRow({},explanation_);
        auto snap=FemLoadSnapshot::current(owner);
        for(int i=0;i<2;++i){
            auto* row=new QHBoxLayout;
            auto* field=fields_[i]=new QLineEdit(this);
            field->setObjectName(i?"wireLoadB":"wireLoadA");
            row->addWidget(field);
            if(snap&&snap->history.axis()==analysis::LoadAxis::Seconds&&snap->history.quantity()==analysis::LoadQuantity::ForceN&&
               snap->history.knots().front().position==0.){
                auto* paste=new QToolButton(this);paste->setIcon(resource_icon("file-copy"));
                paste->setToolTip(tr("Use the copied force history from Mechanisms"));
                paste->setObjectName(i?"wireLoadPasteB":"wireLoadPasteA");
                row->addWidget(paste);
                connect(paste,&QToolButton::clicked,this,[field,snap]{
                    QStringList pairs;
                    for(const auto& [t,f]:snap->history.knots())pairs<<input_number(t)+"="+input_number(f);
                    field->setText(pairs.join("; "));
                });
                if(i)connect(split_,&QComboBox::currentIndexChanged,paste,[this,paste]{paste->setEnabled(split_->currentData().toInt()>=0);});
                paste->setEnabled(!i||split_->currentData().toInt()>=0);
            }
            form->addRow(i?"B [N]":"A [N]",row);
            connect(field,&QLineEdit::textChanged,this,[this]{update_program();});
        }
        body->addLayout(form);
        split_->setToolTip(tr("Each group retains the relative magnitudes and directions of its nodal forces."));
        auto* hint=new QLabel(tr("Time [s] = sum of force magnitudes [N]. Negative values reverse the forces. Moments and temperature stay fixed."),this);
        hint->setWordWrap(true);body->addWidget(hint);
        auto* note=new QLabel(tr("OK keeps the history only while this study remains active and unchanged."),this);
        note->setWordWrap(true);body->addWidget(note);
        chart_=new TimeSeriesChart(this);chart_->setObjectName("wireLoadChart");
        chart_->setMinimumHeight(198);chart_->unit="N";body->addWidget(chart_,1);
        reading_=new QLabel(this);reading_->setObjectName("wireLoadReading");body->addWidget(reading_);
        add_playback(this,body,"wireLoad");
        auto* row=new QHBoxLayout;
        scale_=new ui::DecimalDoubleSpinBox(this);scale_->setRange(0,1.e6);scale_->setDecimals(3);
        scale_->setObjectName("wireLoadScale");scale_->setSuffix(" ×");
        scale_->setValue(initial.magnification.value_or(1.));
        auto* fit=new QPushButton(tr("Fit magnification to model"),this);
        fit->setObjectName("wireLoadFit");
        scale_->setToolTip(tr("Deformation magnification"));
        scale_->setAccessibleName(tr("Deformation magnification"));
        row->addWidget(scale_);row->addWidget(fit);row->addStretch();
        body->addLayout(row);
        auto* actions=new QHBoxLayout;
        repeat_=new QCheckBox(tr("Repeat"),this);repeat_requested_=initial.repeat;
        connect(repeat_,&QCheckBox::clicked,this,[this](bool on){repeat_requested_=on;});
        repeat_->setObjectName("wireLoadRepeat");
        repeat_->setToolTip(tr("Repeat requires equal start and end forces."));
        save_=new QPushButton(resource_icon("export"),tr("Save video"),this);
        save_->setObjectName("wireLoadVideo");
        save_->setToolTip(tr("Animation duration must be between 0.3 and 30 seconds."));
        auto* status=new QLabel(this);
        status->setObjectName("wireLoadStatus");
        status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        labels_=new QCheckBox(tr("Node numbers and force signs"),this);
        labels_->setObjectName("wireLoadLabels");labels_->setChecked(initial.labels);
        connect(labels_,&QCheckBox::toggled,this,[this]{if(valid_&&preview)preview();});
        actions->addWidget(repeat_);actions->addWidget(labels_);actions->addStretch();actions->addWidget(save_);body->addLayout(actions);
        status->setFixedHeight(fontMetrics().height()+4);body->addWidget(status);
        connect(split_,&QComboBox::currentIndexChanged,this,[this]{change_groups();});
        connect(scale_,&QDoubleSpinBox::valueChanged,this,[this]{automatic_=false;if(valid_&&preview)preview();});
        connect(fit,&QPushButton::clicked,this,[this]{scale_->setValue(fit_);automatic_=true;});
        connect(play_,&QAction::triggered,this,[this]{
            start_=chart_->time>=chart_->duration?0.:chart_->time;
            clock_.start();tick_.start(16);show_at(start_);
        });
        connect(&tick_,&QTimer::timeout,this,[this]{
            double t=start_+clock_.elapsed()*.001;
            if(t>=chart_->duration){
                if(repeat_->isEnabled()&&repeat_->isChecked())t=std::fmod(t,chart_->duration);
                else{t=chart_->duration;pause();}
            }
            show_at(t);
        });
        connect(pause_,&QAction::triggered,this,[this]{pause();});
        connect(stop_,&QAction::triggered,this,[this]{pause();show_at(0.);});
        chart_->seek=[this](double t){pause();show_at(t);};
        connect(timeline_,&QSlider::valueChanged,this,[this](int v){pause();show_at(chart_->duration*(v/1000.));});
        connect(save_,&QPushButton::clicked,this,[this,status]{
            pause();
            const auto time=chart_->time;
            try{
                status->setText(export_video(chart_->duration,[this](double phase){show_at(phase*chart_->duration);},
                    [this,status](int frame,int count){status->setText(tr("Saving video: %1 / %2 frames").arg(frame).arg(count));}));
            }catch(const std::exception& e){status->setText(tr(e.what()));}
            show_at(time);status->setToolTip(status->text());
        });
        connect(this,&QDialog::finished,this,[this]{tick_.stop();preview={};});
        change_groups();
        set_initial_size({480,0});
    }
protected:
    bool submit()override{
        if(!valid_)return false;
        pause();
        commit({groups_->axis,points(),automatic_?std::nullopt:std::optional(scale_->value()),repeat_requested_,labels()});
        return true;
    }
};
} // namespace zima::app
