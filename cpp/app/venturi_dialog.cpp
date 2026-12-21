#include "application_settings.hpp"
#include <QTemporaryDir>
#include <QSettings>
#include "venturi_dialog.hpp"
#include "equation_curve_dialog.hpp"
#include "playback_controls.hpp"
#include "time_series_chart.hpp"
#include <zima/flow/venturi.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/viewer/result_palette.hpp>
#include <QApplication>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QPointer>
#include <QEventLoop>
#include <array>
#include <stdexcept>
#include <iostream>

namespace zima::app {
namespace {
using flow::OperatingPoint;
using flow::Venturi;

sketcher::CurveEquation profile_equation(double diameter_mm, double throat_mm) {
    // One meridian, in mm, for the existing Curve by equation command.
    // Compress only the parameter intervals on the two straight ends.
    // The four C1 transitions then lie exactly on dyadic fit boundaries.
    return {"din*(t+2-2*max(0,1-t)^2+2*max(0,t-15)^2)/2",
        "din/2-(din-dth)/4*(cos(pi*max(0,min(1,(t-7)/8)))-cos(pi*max(0,min(1,(t-1)/4))))",
        "0","16",QStringLiteral("din = %1\ndth = %2").arg(diameter_mm,0,'f',3).arg(throat_mm,0,'f',3).toStdString()};
}

// Cache the stationary field, streamline paths and travel-time integrals.
// The timer only moves tracers and repaints. All tracks use the same clock.
class FlowView final : public QWidget {
    static constexpr int steps = 600;
    struct Track {
        QPolygonF points;
        std::array<double,steps+1> time{};
    };
    std::array<Track,7> tracks_;
    QPolygonF upper_, lower_;
    QImage field_;
    double lo_{}, hi_{};
    QString suffix_;
    QRectF duct() const {
        const double w = std::min(width()-16.,10.*(height()-fontMetrics().height()-20.));
        return {(width()-w)/2,6.,w,w/10.};
    }

    void probe(QMouseEvent* e) {
        const auto box = duct();
        seek(std::clamp((e->position().x()-box.left())/box.width(),0.,1.));
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button()==Qt::LeftButton) probe(e);
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (e->buttons().testFlag(Qt::LeftButton)) probe(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        if (field_.isNull()) return;
        const auto box=duct();
        const QColor ink=palette().text().color();
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(box,field_);
        const auto map=QTransform::fromTranslate(box.left(),box.center().y()).scale(box.width(),box.height()/2.);
        p.setPen(QPen(ink,1.4));
        p.drawPolyline(map.map(upper_));
        p.drawPolyline(map.map(lower_));
        for (const auto& track:tracks_) {
            const auto path=map.map(track.points);
            p.setPen(QPen(QColor(0,0,0,75),1.9));
            p.drawPolyline(path);
            p.setPen(QPen(QColor(255,255,255,160),.85));
            p.drawPolyline(path);
            p.setPen(QPen(QColor(0,0,0,148),.85));
            p.setBrush(Qt::white);
            // A whole animation cycle adds exactly 18 injection intervals.
            for(double t=std::fmod(phase*18.,1.)/18.;t<track.time.back();t+=1./18.) {
                const auto j=std::upper_bound(track.time.begin(),track.time.end(),t)-track.time.begin();
                const double a=(t-track.time[j-1])/(track.time[j]-track.time[j-1]);
                p.drawEllipse(path[j-1]*(1.-a)+path[j]*a,2.4,2.4);
            }
        }
        const double x=box.left()+station*box.width();
        p.setPen(QPen(ink,1.,Qt::DashLine));
        p.drawLine(QPointF(x,box.top()),QPointF(x,box.bottom()));
        const int row=fontMetrics().height()+4;
        const auto label=[&](double v){return locale().toString(v,'g',5)+suffix_;};
        const auto a=label(lo_),b=label(hi_);
        const int margin=std::max(fontMetrics().horizontalAdvance(a),fontMetrics().horizontalAdvance(b))+16;
        const QRect band(margin,height()-row/2-5,width()-2*margin,10);
        if(hi_==lo_) p.fillRect(band,viewer::scalar_field_color(.5));
        else {
            QLinearGradient colors(band.topLeft(),band.topRight());
            for(int i=0;i<5;++i)colors.setColorAt(.25*i,viewer::scalar_field_color(.25*i));
            p.fillRect(band,colors);
        }
        p.drawText(8,height()-row,margin,row,Qt::AlignVCenter|Qt::AlignLeft,a);
        p.drawText(width()-margin-8,height()-row,margin,row,Qt::AlignVCenter|Qt::AlignRight,b);
    }

public:
    double station{Venturi::throat},phase{};
    std::function<void(double)> seek;
    explicit FlowView(QWidget* parent):QWidget(parent) {
        setObjectName("venturiField");
        setMinimumWidth(440);
        setFixedHeight(125+fontMetrics().height());
        setCursor(Qt::CrossCursor);
    }

    void trace(const Venturi& tube) {
        upper_.clear();lower_.clear();
        for(int i=0;i<=steps;++i) {
            const double x=double(i)/steps, radius=tube.radius_ratio(x);
            upper_<<QPointF(x,-radius);
            lower_<<QPointF(x,radius);
        }
        for(int j=0;j<int(tracks_.size());++j) {
            auto& track=tracks_[j];
            track.points.clear();
            const double inlet=(j-3)*.255;
            double previous=0.;
            for(int i=0;i<=steps;++i) {
                const double x=double(i)/steps;
                const double eta=tube.streamline(x,inlet*inlet);
                track.points<<QPointF(x,std::copysign(eta,inlet)*tube.radius_ratio(x));
                const double dt=1./tube.sample(x,eta,{.1,1.,1.}).axial_m_s;
                if(i)track.time[i]=track.time[i-1]+.5*(previous+dt)/steps;
                previous=dt;
            }
        }
    }

    void draw_field(const Venturi& tube,OperatingPoint op,bool pressure) {
        suffix_=pressure?" Pa":" m/s";
        constexpr int half=60;
        field_=QImage(half*20+1,2*half+1,QImage::Format_ARGB32_Premultiplied);
        field_.fill(Qt::transparent);
        const auto value=[&](double x,double r){
            const auto s=tube.sample(x,r,op);
            return pressure?s.pressure_change_Pa:s.speed_m_s;
        };
        lo_=hi_=value(0.,0.);
        for(int i=0;i<=steps;++i) for(int j=0;j<=32;++j) {
            const double v=value(double(i)/steps,j/32.);
            lo_=std::min(lo_,v);hi_=std::max(hi_,v);
        }
        std::array<QRgb,256> lut;
        for(int i=0;i<256;++i)lut[i]=viewer::scalar_field_color(i/255.).rgb();
        for(int i=0;i<field_.width();++i) {
            const double x=double(i)/(field_.width()-1), radius=tube.radius_ratio(x)*half;
            for(int j=0;j<=radius;++j) {
                const double v=value(x,j/radius);
                const auto color=lut[hi_>lo_?std::clamp(qRound(255.*(v-lo_)/(hi_-lo_)),0,255):128];
                field_.setPixel(i,half+j,color);
                field_.setPixel(i,half-j,color);
            }
        }
        update();
    }
    double maximum_speed(const Venturi& tube,OperatingPoint op) const {
        double peak=0.;
        for(int i=0;i<=steps;++i)
            peak=std::max(peak,tube.sample(double(i)/steps,1.,op).speed_m_s);
        return peak;
    }
};

class VenturiDialog final : public ui::PropertiesSubWindow, private PlaybackControls {
    QComboBox *fluid_,*quantity_;
    QDoubleSpinBox *inlet_,*throat_,*speed_;
    FlowView* view_;
    TimeSeriesChart* chart_;
    QLabel* summary_;
    QPushButton* save_;
    QTimer tick_;
    QElapsedTimer clock_;
    double start_{},ratio_{};
    std::optional<Venturi> tube_;
    OperatingPoint op_;
    static constexpr double cycle=5.;

    bool submit() override { return true; }
    void frame(double phase) {
        view_->phase=phase;
        view_->update();
        show_playback(tick_.isActive(),phase,cycle);
    }
    void pause() {
        tick_.stop();
        frame(view_->phase);
    }
    void select(double fraction) {
        view_->station=fraction;
        chart_->time=chart_->duration*fraction;
        chart_->update();
        view_->update();
    }
    void refresh() {
        pause();
        const double ratio=throat_->value()/inlet_->value();
        op_={.001*inlet_->value(),speed_->value(),fluid_->currentData().toDouble()};
        QString error;
        if(ratio<.25 || ratio>1.) {
            error=tr("The throat diameter must be 25–100% of the inlet diameter.");
        } else {
            if(ratio!=ratio_) {
                tube_.emplace(ratio);
                ratio_=ratio;
                view_->trace(*tube_);
            }
            if(fluid_->currentIndex()==1 && view_->maximum_speed(*tube_,op_)>100.)
                error=tr("Reduce the inlet speed. Air exceeds 100 m/s in this incompressible model.");
        }
        const bool ok=error.isEmpty();
        save_->setEnabled(ok);
        for(auto* a:{play_,stop_})a->setEnabled(ok);
        timeline_->setEnabled(ok);
        view_->setVisible(ok);
        chart_->setVisible(ok);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(ok);
        if(!ok) {
            summary_->setText(error);
            return;
        }
        const auto number=[this](double v){return locale().toString(v,'g',6);};
        const auto p=tube_->sample(Venturi::throat,0.,op_);
        summary_->setText(tr("Flow %1 L/s    ·    Mean throat speed %2 m/s    ·    Throat axis Δp %3 Pa")
            .arg(number(1000.*tube_->volume_m3_s(op_)),number(tube_->mean_speed(Venturi::throat,op_)),
                 number(p.pressure_change_Pa)));
        const bool pressure=quantity_->currentIndex()==1;
        view_->draw_field(*tube_,op_,pressure);
        chart_->duration=.5*op_.diameter_m*1000.*Venturi::length_in_radii;
        chart_->unit=pressure?"Pa":"m/s";
        chart_->lines={{0,tr("Tube axis"),{}},{1,tr("Wall"),{}}};
        for(int i=0;i<=600;++i) for(int j=0;j<2;++j) {
            const auto v=tube_->sample(i/600.,double(j),op_);
            chart_->lines[j].y.push_back(pressure?v.pressure_change_Pa:v.speed_m_s);
        }
        chart_->scale();
        select(view_->station);
        frame(0.);
    }
public:
    VenturiDialog(QWidget* owner,const QMap<QString,QString>& translations,const QString& directory)
        :PropertiesSubWindow(tr("CFD – Venturi tube"),owner) {
        setObjectName("venturiDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({864,0});
        set_centered_on_show();
        auto* body=content_layout();
        auto* inputs=new QGridLayout;
        const auto field=[&](int row,int column,const QString& label,QWidget* editor) {
            auto* name=new QLabel(label,this);
            name->setBuddy(editor);
            inputs->addWidget(name,row,2*column);
            inputs->addWidget(editor,row,2*column+1);
            inputs->setColumnStretch(2*column+1,1);
        };
        const auto spin=[&](const char* id,double value,double low,double high,const QString& unit) {
            auto* s=new ui::DecimalDoubleSpinBox(this);
            s->setObjectName(id);s->setDecimals(3);s->setRange(low,high);s->setSuffix(unit);
            s->setValue(value);s->setKeyboardTracking(false);
            connect(s,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});
            return s;
        };
        fluid_=new QComboBox(this);
        fluid_->setObjectName("venturiFluid");
        fluid_->addItem(tr("Water")+"   1 000 kg/m³",1000.);
        fluid_->addItem(tr("Air")+"   "+locale().toString(1.225)+" kg/m³",1.225);
        quantity_=new QComboBox(this);
        quantity_->setObjectName("venturiQuantity");
        quantity_->addItems({tr("Speed"),tr("Pressure difference")+" Δp"});
        inlet_=spin("venturiInlet",100.,1.,10000.," mm");
        throat_=spin("venturiThroat",50.,.25,10000.," mm");
        speed_=spin("venturiSpeed",2.,.001,100.," m/s");
        field(0,0,tr("Fluid"),fluid_);
        field(1,0,tr("Field"),quantity_);
        field(0,1,tr("Inlet diameter"),inlet_);
        field(1,1,tr("Throat diameter"),throat_);
        field(0,2,tr("Inlet speed"),speed_);
        auto* load=new QPushButton(tr("Load equation…"),this);
        load->setObjectName("venturiLoad");
        load->setToolTip(tr("Load a Venturi wall profile with the original equations and edited diameters."));
        save_=new QPushButton(tr("Save equation…"),this);
        save_->setObjectName("venturiSave");
        save_->setToolTip(tr("Save the wall profile in mm for Sketcher → Curve by equation."));
        auto* files=new QHBoxLayout;
        files->addWidget(load);
        files->addWidget(save_);
        inputs->addLayout(files,1,4,1,2);
        connect(load,&QPushButton::clicked,this,[this,translations,directory] {
            pause();
            const auto path=open_file(this,tr("Load equation…"),directory,tr("Curve equation (*.txt)"),translations);
            if(!path.isEmpty()&&!read_profile(path))
                show_submission_error(tr("Use a Venturi profile with the original equations and valid diameters in mm."));
        });
        body->addLayout(inputs);
        connect(save_,&QPushButton::clicked,this,[this,translations,directory] {
            pause();
            const auto path=save_file(this,tr("Save equation…"),directory,tr("Curve equation (*.txt)"),"txt",translations);
            if(!path.isEmpty()&&!write_profile(path))
                show_submission_error(tr("Cannot save the curve equation."));
        });
        summary_=new QLabel(this);
        summary_->setObjectName("venturiSummary");
        summary_->setWordWrap(true);
        body->addWidget(summary_);
        view_=new FlowView(this);
        body->addWidget(view_);
        chart_=new TimeSeriesChart(this);
        chart_->setObjectName("venturiChart");
        chart_->axis_label="x [mm]";
        chart_->setFixedHeight(10*fontMetrics().height()+38);
        chart_->seek=[this](double position){select(position/chart_->duration);};
        view_->seek=[this](double x){select(x);};
        body->addWidget(chart_);
        for(QWidget* plot:std::array<QWidget*,2>{view_,chart_}) {
            auto policy=plot->sizePolicy();
            policy.setRetainSizeWhenHidden(true);
            plot->setSizePolicy(policy);
        }
        auto* note=new QLabel(tr("Steady, incompressible, inviscid flow. Δp is relative to the inlet. No losses or cavitation. Playback time is illustrative."),this);
        note->setWordWrap(true);
        body->addWidget(note);
        add_playback(this,body,"venturi");
        for(auto* box:{fluid_,quantity_})connect(box,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        connect(play_,&QAction::triggered,this,[this] {
            start_=view_->phase;clock_.start();tick_.start(33);frame(start_);
        });
        connect(&tick_,&QTimer::timeout,this,[this]{frame(std::fmod(start_+clock_.elapsed()/(cycle*1000.),1.));});
        connect(pause_,&QAction::triggered,this,[this]{pause();});
        connect(stop_,&QAction::triggered,this,[this]{tick_.stop();frame(0.);});
        connect(timeline_,&QSlider::valueChanged,this,[this](int v){tick_.stop();frame(v/1000.);});
        refresh();
    }
    bool read_profile(const QString& path) {
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly))return false;
        const auto eq=parse_curve_equation(file.read(8193));
        if(!eq||!file.atEnd()||file.error()!=QFileDevice::NoError)return false;
        // Only this analytic wall family is supported. Never infer a tube
        // from the endpoints of an unrelated sketch or a display polyline.
        const auto expected=profile_equation(100.,50.);
        if(eq->x!=expected.x||eq->y!=expected.y||eq->start!=expected.start||eq->end!=expected.end)return false;
        double inlet, throat;
        try {
            (void)sketcher::equation_geometry(*eq);
            const auto vars=document::RelationProgram(eq->parameters).evaluate({},12);
            inlet=std::get<double>(vars.at("din").data);
            throat=std::get<double>(vars.at("dth").data);
        } catch(const std::exception&) { return false; }
        const auto valid=[](const QDoubleSpinBox* box,double v){
            return v>=box->minimum() && v<=box->maximum() && std::abs(v-std::round(1000.*v)/1000.)<1.e-9;
        };
        if(!valid(inlet_,inlet)||!valid(throat_,throat)||throat<.25*inlet||throat>inlet)return false;
        const QSignalBlocker first(inlet_), second(throat_);
        inlet_->setValue(inlet);
        throat_->setValue(throat);
        refresh();
        return true;
    }
    bool write_profile(const QString& path) const {
        const auto eq=profile_equation(inlet_->value(),throat_->value());
        try { (void)sketcher::equation_geometry(eq); }
        catch(const std::exception&) { return false; }
        const auto text=curve_equation_text(eq);
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly)&&file.write(text)==text.size()&&file.commit();
    }
};
} // namespace

QDialog* create_venturi_dialog(QWidget* parent,const QMap<QString,QString>& translations,const QString& directory) {
    return new VenturiDialog(parent,translations,directory);
}

#include "venturi_ui_verification.inc"
} // namespace zima::app
