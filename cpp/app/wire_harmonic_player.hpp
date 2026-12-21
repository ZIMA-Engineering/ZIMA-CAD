#pragma once
#include "wire_mode_player.hpp"
#include "wire_load_cycle.hpp"
#include "time_series_chart.hpp"
#include <QComboBox>

namespace zima::app {
struct WireHarmonicSettings {
    int axis{-1};
    double density{7850.},damping{2.},percent{1.},frequency{-1.},scale{-1.},cycle{2.};
    bool original{true};
};

// Precompute both quadratures of the centreline. A playback tick only
// combines them at one phase and never assembles or solves the model.
class WireHarmonicDrawing {
    using Point=workspace::truss::Point;
    struct Sample {Point base,a,b;double amplitude;};
    struct Stroke {Sample first,last;std::string color;};
    std::vector<Stroke> strokes_;
    double peak_{},span_{};
public:
    double peak()const{return peak_;}
    double scale()const{return peak_>0?std::max(.001,.06*span_/peak_):1.;}
    void prepare(const workspace::truss::Mesh& mesh,const workspace::truss::HarmonicField& result,double factor){
        using namespace kernel;
        using namespace wire_results;
        strokes_.clear();peak_=0.;
        auto lo=mesh.nodes.front(),hi=lo;
        for(auto p:mesh.nodes){
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        span_=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z});
        for(const auto& edge:mesh.members){
            const auto start=mesh.nodes[edge.a],chord=dimension_sub(mesh.nodes[edge.b],start);
            const Shape cosine(mesh,edge,result.cosine),sine(mesh,edge,result.sine);
            const auto at=[&](double t){
                const auto a=dimension_scale(cosine.displacement(t),factor);
                const auto b=dimension_scale(sine.displacement(t),factor);
                const auto amplitude=harmonic_amplitude(a,b);
                peak_=std::max(peak_,amplitude);
                return Sample{dimension_add(start,dimension_scale(chord,t)),a,b,amplitude};
            };
            auto previous=at(0.);
            const int count=result.cosine.rotation_rad.empty()?12:3;
            for(int j=1;j<=count;++j){
                const auto next=at(double(j)/count);
                strokes_.push_back({previous,next,{}});previous=next;
            }
        }
        for(auto& line:strokes_){
            const auto v=(line.first.amplitude+line.last.amplitude)*.5;
            line.color=viewer::scalar_field_color(peak_>0?v/peak_:0.).name().toStdString();
        }
    }
    void append(kernel::ViewerMesh& out,double unit,double phase,double scale)const{
        using namespace kernel;
        const double a=scale*std::cos(2*std::numbers::pi*phase),b=scale*std::sin(2*std::numbers::pi*phase);
        const auto at=[&](const Sample& p){
            const auto delta=dimension_add(dimension_scale(p.a,a),dimension_scale(p.b,b));
            return dimension_scale(dimension_add(p.base,delta),1./unit);
        };
        out.edges.reserve(out.edges.size()+strokes_.size());
        for(const auto& stroke:strokes_){
            auto& e=out.edges.emplace_back();
            e.reference={"wire:harmonic","fem:region:wire:solved",{}};
            e.overlay=true;e.color=stroke.color;e.points={at(stroke.first),at(stroke.last)};
        }
    }
};

class WireHarmonicPlayer final : public WireVibrationPlayer {
    const workspace::truss::HarmonicBasis& basis_;
    const workspace::truss::Mesh& mesh_;
    const workspace::truss::Definition& definition_;
    std::optional<workspace::truss::HarmonicLoad> load_;
    workspace::truss::FrequencySweep sweep_;
    QComboBox* pattern_;
    QDoubleSpinBox *density_,*damping_,*percent_,*frequency_;
    bool fixed_mass_{};
    QPushButton* maximum_;
    TimeSeriesChart* chart_;
    WireHarmonicDrawing drawing_;
    double ratio()const{return !fixed_mass_?std::sqrt(basis_.density_kg_m3/density_->value()):1.;}
    double force_scale()const{return percent_->value()*.01;}
    void select_frequency(double f){
        const QSignalBlocker block(frequency_);
        frequency_->setValue(f);
        const auto hz=frequency_->value();
        const auto field=load_->at(std::min(hz/ratio(),basis_.limit_Hz),.01*damping_->value());
        drawing_.prepare(basis_.mesh,field,force_scale());
        chart_->time=hz;chart_->load_value=field.peak_mm*force_scale();chart_->update();
        if(hz==0.)pause();
        show_at(hz==0.?0.:phase_);
        play_->setEnabled(hz>0.&&!tick_.isActive());timeline_->setEnabled(hz>0.);
        findChild<QPushButton*>("wireHarmonicVideo")->setEnabled(hz>0.);
    }
    void update_plot(double requested=-1.){
        const auto k=ratio();
        chart_->duration=basis_.limit_Hz*k;
        chart_->lines={{0,tr("Max. joint amplitude"),{}}};
        chart_->load_times.clear();
        for(const auto& v:sweep_.samples){
            chart_->load_times.push_back(v.Hz*k);
            chart_->lines.front().y.push_back(v.mm*force_scale());
        }
        chart_->scale();
        const QSignalBlocker block(frequency_);
        frequency_->setMaximum(std::floor(chart_->duration*1.e6)*1.e-6);
        maximum_->setText(tr("Peak")+"  "+locale().toString(sweep_.maximum.Hz*k,'g',6)+" Hz");
        select_frequency(requested<0?sweep_.maximum.Hz*k:requested);
    }
    void recalculate(double requested=-1.){
        sweep_=load_->sweep(.01*damping_->value());
        update_plot(requested);
    }
    void project(double requested=-1.){
        std::vector<workspace::truss::Vector> forces;
        const auto g=wire_results::ForceGroups::make(mesh_,definition_,pattern_->currentData().toInt()).value();
        for(std::size_t j=0;j<g.group.size();++j){
            auto v=definition_.joints[j].force_N;
            if(g.group[j])for(auto& x:v)x=-x;
            forces.push_back(v);
        }
        load_.emplace(basis_,forces);
        recalculate(requested);
    }
public:
    std::function<void(const WireHarmonicSettings&)> commit;
    double frequency()const{return frequency_->value();}
    double response()const{return chart_->load_value.value();}
    QString caption()const override{
        const auto fmt=[this](double x){return locale().toString(x,'g',5);};
        return pattern_->currentText()+"    "+fmt(frequency())+" Hz    ζ = "+fmt(damping_->value())+
            " %    "+tr("Max. joint amplitude")+" "+fmt(response())+" mm    ×"+fmt(amplitude_->value())+
            "    "+tr("Phase")+" "+locale().toString(360.*phase_,'f',0)+"°";
    }
    QString legend()const override{return tr("Amplitude [mm]");}
    double legend_max()const override{return drawing_.peak();}
    void append(kernel::ViewerMesh& out,double unit)const override{
        drawing_.append(out,unit,frequency()>0.?phase_:0.,amplitude_->value());
    }
    WireHarmonicPlayer(QWidget* owner,const workspace::truss::HarmonicBasis& basis,
                       const workspace::truss::Mesh& mesh,const workspace::truss::Definition& d,
                       const WireHarmonicSettings& initial,bool fixed_mass=false)
        :WireVibrationPlayer(tr("Forced vibration"),owner),basis_(basis),mesh_(mesh),definition_(d){
        setObjectName("wireHarmonicPlayer");
        auto* body=content_layout();
        auto* form=new QFormLayout;
        pattern_=new QComboBox(this);pattern_->setObjectName("wireHarmonicPattern");
        pattern_->addItem(tr("In phase"),-1);
        for(int i=0;i<3;++i)if(wire_results::ForceGroups::make(mesh,d,i))
            pattern_->addItem(tr("Opposite phase along %1").arg(QString("XYZ").at(i)),i);
        pattern_->setCurrentIndex(std::max(0,pattern_->findData(initial.axis)));
        form->addRow(tr("Excitation"),pattern_);
        density_=spin("wireHarmonicDensity",.001,1.e6,initial.density," kg/m³");
        fixed_mass_=fixed_mass;
        percent_=spin("wireHarmonicForce",.001,10000.,initial.percent," %");
        damping_=spin("wireHarmonicDamping",.1,100.,initial.damping," %");
        damping_->setSingleStep(.5);
        form->addRow(tr("Nodal force amplitude"),percent_);
        if(fixed_mass)density_->hide();
        else form->addRow(tr("Density"),density_);
        form->addRow(tr("Modal damping"),damping_);
        body->addLayout(form);
        chart_=new TimeSeriesChart(this);chart_->setObjectName("wireHarmonicChart");
        chart_->setMinimumHeight(174);chart_->axis_label="f [Hz]";chart_->unit="mm";
        body->addWidget(chart_);
        auto* row=new QHBoxLayout;
        frequency_=spin("wireHarmonicFrequency",0.,1.e9,0.," Hz");
        frequency_->setDecimals(6);frequency_->setSingleStep(.1);
        maximum_=new QPushButton(this);maximum_->setObjectName("wireHarmonicPeak");
        row->addWidget(frequency_,1);row->addWidget(maximum_);body->addLayout(row);
        auto* note=new QLabel(tr("Steady harmonic response to a percentage of the nodal forces. No moments, heating or added mass. Playback is slowed or accelerated."),this);
        note->setWordWrap(true);body->addWidget(note);
        add_transport("wireHarmonic",initial.cycle,initial.scale,initial.original,true);
        project(initial.frequency);
        if(initial.scale<0.)amplitude_->setValue(drawing_.scale());
        chart_->seek=[this](double f){select_frequency(f);};
        connect(frequency_,&QDoubleSpinBox::valueChanged,this,[this](double f){select_frequency(f);});
        connect(maximum_,&QPushButton::clicked,this,[this]{select_frequency(sweep_.maximum.Hz*ratio());});
        connect(pattern_,&QComboBox::currentIndexChanged,this,[this]{project();});
        connect(density_,&QDoubleSpinBox::valueChanged,this,[this]{update_plot();});
        connect(percent_,&QDoubleSpinBox::valueChanged,this,[this]{update_plot(frequency());});
        connect(damping_,&QDoubleSpinBox::valueChanged,this,[this]{recalculate(frequency());});
        set_initial_size({404,0});
    }
protected:
    bool submit()override{
        pause();
        commit({pattern_->currentData().toInt(),density_->value(),damping_->value(),percent_->value(),
                frequency(),amplitude_->value(),cycle_->value(),original()});
        return true;
    }
};
} // namespace zima::app
