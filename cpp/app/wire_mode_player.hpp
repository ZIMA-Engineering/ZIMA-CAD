#pragma once
#include "playback_controls.hpp"
#include "wire_fem_results.hpp"
#include <zima/workspace/truss_modes.hpp>
#include <zima/viewer/result_palette.hpp>
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>

namespace zima::app {
struct WireModeSettings {
    int row{};
    double density{7850.},cycle{2.},amplitude{6.};
    bool original{true};
};

// Prepared once per mode. The centreline is a normalized display field.
// In a pure torsional mode that line stays still, so show transverse arms.
class WireModeDrawing {
    using Point=workspace::truss::Point;
    struct Sample {Point base,delta;};
    struct Stroke {Sample a,b;std::string color;};
    std::vector<Stroke> strokes_;
    double span_{},peak_{};
    bool twist_{};
    static double norm(Point v){return std::hypot(v.x,v.y,v.z);}
public:
    bool twist()const{return twist_;}
    void prepare(const workspace::truss::ModeSet& modes,int row){
        using namespace kernel;
        using namespace wire_results;
        const auto& mesh=modes.mesh;
        const auto& shape=modes.modes.at(row);
        Point lo=mesh.nodes.front(),hi=lo;
        for(auto p:mesh.nodes){
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        span_=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z});
        double rotation=0.;
        for(auto v:shape.rotation)rotation=std::max(rotation,norm(vector(v)));
        FrameResult result;
        result.displacement_mm=shape.translation;
        result.rotation_rad=shape.rotation;
        strokes_.clear();peak_=0.;
        for(const auto& edge:mesh.members){
            const auto a=mesh.nodes[edge.a],b=mesh.nodes[edge.b];
            const Shape curve(mesh,edge,result);
            Sample last{a,curve.ua};
            peak_=std::max(peak_,norm(last.delta));
            const int count=shape.rotation.empty()?12:3;
            for(int j=1;j<=count;++j){
                const double t=double(j)/count;
                Sample next{dimension_add(a,dimension_scale(dimension_sub(b,a),t)),curve.displacement(t)};
                strokes_.push_back({last,next,{}});
                peak_=std::max(peak_,norm(next.delta));last=next;
            }
        }
        twist_=peak_<1.e-8*rotation*span_;
        if(twist_){
            for(auto& line:strokes_)line.a.delta=line.b.delta=Point{};
            peak_=0.;
            for(const auto& e:mesh.members){
                const auto x=dimension_unit(dimension_sub(mesh.nodes[e.b],mesh.nodes[e.a]));
                const auto y=dimension_unit(dimension_cross(x,std::abs(x.z)<.9?Point{0,0,1}:Point{0,1,0}));
                const auto arm=dimension_scale(y,span_*.065);
                for(auto node:{e.a,e.b}){
                    const auto p=mesh.nodes[node];
                    const auto u=dimension_cross(vector(shape.rotation[node]),arm);
                    peak_=std::max(peak_,norm(u));
                    strokes_.push_back({{dimension_sub(p,arm),dimension_scale(u,-1.)},{dimension_add(p,arm),u},{}});
                }
            }
        }
        for(auto& line:strokes_){
            const auto amplitude=(norm(line.a.delta)+norm(line.b.delta))*.5;
            line.color=viewer::scalar_field_color(peak_>0?amplitude/peak_:0.).name().toStdString();
        }
    }
    void append(kernel::ViewerMesh& out,double unit,double amplitude)const{
        using namespace kernel;
        const double f=peak_>0?amplitude*.01*span_/peak_:0.;
        const auto at=[&](Sample s){return dimension_scale(dimension_add(s.base,dimension_scale(s.delta,f)),1./unit);};
        out.edges.reserve(out.edges.size()+strokes_.size());
        for(const auto& line:strokes_){
            auto& e=out.edges.emplace_back();
            e.reference={"wire:mode","fem:region:wire:solved",{}};
            e.overlay=true;e.color=line.color;e.points={at(line.a),at(line.b)};
        }
    }
};

class WireVibrationPlayer : public ui::PropertiesSubWindow, protected PlaybackControls {
protected:
    QDoubleSpinBox *cycle_{},*amplitude_{};
    QCheckBox* original_{};
    QElapsedTimer clock_;
    QTimer tick_;
    double start_{},phase_{};
    WireVibrationPlayer(const QString& title,QWidget* owner):PropertiesSubWindow(title,owner){
        setAttribute(Qt::WA_DeleteOnClose);
    }
    void pause(){tick_.stop();play_->setEnabled(true);pause_->setEnabled(false);}
    void show_at(double t){
        phase_=t;
        show_playback(tick_.isActive(),t,cycle_->value());
        if(!timeline_->isEnabled())play_->setEnabled(false);
        if(preview)preview();
    }
    QDoubleSpinBox* spin(const QString& id,double low,double high,double initial,const QString& unit){
        auto* field=new ui::DecimalDoubleSpinBox(this);
        field->setObjectName(id);field->setDecimals(3);field->setRange(low,high);
        field->setValue(initial);field->setSuffix(unit);field->setKeyboardTracking(false);return field;
    }

    void add_transport(const QString& prefix,double cycle,double amplitude,bool original,bool forced=false){
        auto* body=content_layout();
        // Long localized transport labels must leave the entire phase range usable.
        add_playback(this,body,prefix,true);
        auto* controls=new QFormLayout;
        amplitude_=forced?spin(prefix+"Amplitude",0.,1.e9,amplitude," ×"):spin(prefix+"Amplitude",0.,50.,amplitude," %");
        cycle_=spin(prefix+"Duration",.3,30.,cycle," s");
        controls->addRow(forced?tr("Display scale"):tr("Display amplitude (% of span)"),amplitude_);
        controls->addRow(tr("Playback cycle"),cycle_);
        body->addLayout(controls);
        auto* actions=new QHBoxLayout;
        original_=new QCheckBox(tr("Original shape"),this);
        original_->setChecked(original);original_->setObjectName(prefix+"Original");
        auto* save=new QPushButton(resource_icon("export"),tr("Save video"),this);
        save->setObjectName(prefix+"Video");
        actions->addWidget(original_);actions->addStretch();actions->addWidget(save);body->addLayout(actions);
        auto* status=new QLabel(this);status->setObjectName(prefix+"Status");
        status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        status->setFixedHeight(fontMetrics().height()+4);body->addWidget(status);
        connect(amplitude_,&QDoubleSpinBox::valueChanged,this,[this]{show_at(phase_);});
        connect(original_,&QCheckBox::toggled,this,[this]{show_at(phase_);});
        connect(cycle_,&QDoubleSpinBox::valueChanged,this,[this]{
            start_=phase_;clock_.start();show_at(phase_);
        });
        connect(play_,&QAction::triggered,this,[this]{
            start_=phase_;clock_.start();tick_.start(16);show_at(phase_);
        });
        connect(&tick_,&QTimer::timeout,this,[this]{
            show_at(std::fmod(start_+clock_.elapsed()*.001/cycle_->value(),1.));
        });
        connect(pause_,&QAction::triggered,this,[this]{pause();});
        connect(stop_,&QAction::triggered,this,[this]{pause();show_at(0.);});
        connect(timeline_,&QSlider::valueChanged,this,[this](int v){pause();show_at(v/1000.);});
        connect(save,&QPushButton::clicked,this,[this,status]{
            pause();
            const auto time=phase_;
            try{
                status->setText(export_video(cycle_->value(),[this](double phase){show_at(phase);},
                    [this,status](int frame,int count){status->setText(tr("Saving video: %1 / %2 frames").arg(frame).arg(count));}));
            }catch(const std::exception& e){status->setText(tr(e.what()));}
            show_at(time);status->setToolTip(status->text());
        });
        connect(this,&QDialog::finished,this,[this]{tick_.stop();preview={};});
    }
public:
    std::function<void()> preview;
    std::function<QString(double,const std::function<void(double)>&,const std::function<void(int,int)>&)> export_video;
    bool original()const{return original_->isChecked();}
    virtual QString caption()const=0;
    virtual QString legend()const=0;
    virtual double legend_max()const{return 100.;}
    virtual void append(kernel::ViewerMesh&,double)const=0;
};

class WireModePlayer final : public WireVibrationPlayer {
    const workspace::truss::ModeSet& modes_;
    QTableWidget* table_;
    QLabel* mass_;
    QDoubleSpinBox* density_;
    bool fixed_mass_{};
    int row_{};
    WireModeDrawing drawing_;

    double frequency(int i)const{
        // For uniform density the entire matrix M scales by one scalar.
        return modes_.modes[i].frequency_Hz*(!fixed_mass_?std::sqrt(modes_.density_kg_m3/density_->value()):1.);
    }
    void refresh_values(){
        const auto kg=!fixed_mass_?modes_.mass_kg*density_->value()/modes_.density_kg_m3:modes_.mass_kg;
        mass_->setText(locale().toString(kg,'g',7)+" kg");
        for(int i=0;i<table_->rowCount();++i){
            const auto f=frequency(i);
            table_->item(i,1)->setText(locale().toString(f,'g',7));
            table_->item(i,2)->setText(locale().toString(1000./f,'g',6));
        }
        if(preview)preview();
    }
public:
    std::function<void(const WireModeSettings&)> commit;
    int row()const{return row_;}
    double frequency()const{return frequency(row_);}
    QString caption()const override{
        return tr("Mode %1").arg(row_+1)+"    "+locale().toString(frequency(),'g',6)+" Hz    "+
            tr("Phase")+" "+locale().toString(360.*phase_,'f',0)+"°";
    }
    QString legend()const override{return drawing_.twist()?tr("Relative twist [%]"):tr("Relative amplitude [%]");}
    void append(kernel::ViewerMesh& out,double unit)const override{
        drawing_.append(out,unit,amplitude_->value()*std::cos(2*std::numbers::pi*phase_));
    }
    WireModePlayer(QWidget* owner,const workspace::truss::ModeSet& modes,const WireModeSettings& initial,bool fixed_mass=false)
        :WireVibrationPlayer(tr("Natural frequencies"),owner),modes_(modes){
        setObjectName("wireModePlayer");
        auto* body=content_layout();
        auto* form=new QFormLayout;
        density_=spin("wireModeDensity",.001,1.e6,initial.density," kg/m³");
        fixed_mass_=fixed_mass;
        mass_=new QLabel(this);mass_->setObjectName("wireModeMass");
        if(fixed_mass)density_->hide();
        else form->addRow(tr("Density"),density_);
        form->addRow(tr("Total mass"),mass_);
        body->addLayout(form);
        table_=new QTableWidget(int(modes_.modes.size()),3,this);
        table_->setObjectName("wireModeTable");
        table_->setHorizontalHeaderLabels({tr("Mode shape"),tr("Frequency [Hz]"),tr("Period [ms]")});
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_->verticalHeader()->hide();
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setSelectionMode(QAbstractItemView::SingleSelection);
        for(int i=0;i<table_->rowCount();++i)for(int j=0;j<3;++j){
            auto* cell=new QTableWidgetItem(j==0?QString::number(i+1):QString{});
            cell->setTextAlignment(Qt::AlignCenter);table_->setItem(i,j,cell);
        }
        table_->setFixedHeight(table_->rowCount()*table_->rowHeight(0)+table_->horizontalHeader()->sizeHint().height()+6);
        body->addWidget(table_);
        row_=std::clamp(initial.row,0,table_->rowCount()-1);
        table_->setCurrentCell(row_,0);
        refresh_values();drawing_.prepare(modes_,row_);
        auto* note=new QLabel(tr("Free vibration of the members only. No added mass or prestress. Amplitude and playback speed are illustrative."),this);
        note->setWordWrap(true);body->addWidget(note);
        add_transport("wireMode",initial.cycle,initial.amplitude,initial.original);
        connect(table_,&QTableWidget::currentCellChanged,this,[this](int i){
            if(i<0||row_==i)return;
            row_=i;drawing_.prepare(modes_,i);
            if(!tick_.isActive())show_at(0.);else show_at(phase_);
        });
        connect(density_,&QDoubleSpinBox::valueChanged,this,[this]{refresh_values();});
        show_at(0.);set_initial_size({380,0});
    }
protected:
    bool submit()override{
        pause();
        commit({row_,density_->value(),cycle_->value(),amplitude_->value(),original()});
        return true;
    }
};
} // namespace zima::app
