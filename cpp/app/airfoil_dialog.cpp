#include "airfoil_dialog.hpp"
#include "application_settings.hpp"
#include "equation_curve_dialog.hpp"
#include "playback_controls.hpp"
#include "time_series_chart.hpp"
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/planar_profile.hpp>
#include <zima/flow/sketch_airfoil.hpp>
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/viewer/result_palette.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/workspace/workspace.hpp>
#include <QApplication>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QPointer>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <iostream>
#include <QTextStream>
#include <numbers>
#include <QToolButton>

namespace zima::app {
namespace {
using flow::PanelFlow;
using flow::AirfoilResult;
constexpr double density=1.225;
constexpr double cycle=5.;

class WingView final:public QWidget {
    // All lengths in chord units. Keep equal horizontal and vertical scales.
    static constexpr double left=-.30,span=1.65;
    static constexpr int cols=242,rows=90;
    static constexpr double height_c=span*rows/cols;
    struct Track {
        QPolygonF path;
        std::vector<double> time;
    };
    std::vector<Track> tracks_;
    std::vector<flow::Basis> grid_;
    std::vector<bool> fluid_;
    QPolygonF outline_;
    QImage field_{cols,rows,QImage::Format_RGB32};
    QString low_,high_;
    flow::Velocity wind_;
    std::vector<flow::SkinLoad> skin_;
    double chord_{},pressure_scale_{};
    void draw_loads(QPainter& painter,const QTransform& map,double scale) const {
        if(skin_.empty()||pressure_scale_<=0.)return;
        // The contour is counterclockwise, so (dy,-dx) points outwards.
        // Show a subset of normals spaced in screen coordinates. Suction
        // pulls away, positive pressure points into the skin.
        QPointF last;
        const double spacing=std::max(14.,.037*scale);
        for(std::size_t i=0;i<skin_.size();++i) {
            const auto& l=skin_[i];
            const QPointF mid=map.map(QPointF((l.x0+l.x1)*.5/chord_,(l.y0+l.y1)*.5/chord_));
            const QPointF n(l.y1-l.y0,l.x1-l.x0);
            const auto out=n/std::hypot(n.x(),n.y());
            const double level=l.pressure_pa/pressure_scale_;
            const QColor color=viewer::scalar_field_color(.5+.5*level);
            painter.setPen(QPen(color,4.,Qt::SolidLine,Qt::RoundCap));
            painter.drawLine(map.map(QPointF(l.x0/chord_,l.y0/chord_)),map.map(QPointF(l.x1/chord_,l.y1/chord_)));
            const double length=std::abs(level)*scale*.18;
            if(length<5.||(!last.isNull()&&QLineF(last,mid).length()<spacing))continue;
            last=mid;
            const auto near=mid+out*4.,far=near+out*length;
            const auto tip=level>0.?near:far;
            const auto dir=level>0.?-out:out;
            const double size=std::min(5.,length*.55);
            const auto side=QPointF(dir.y(),-dir.x())*(.6*size);
            painter.setPen(QPen(color,2.,Qt::SolidLine,Qt::RoundCap));
            painter.drawLine(near,far);
            painter.drawLine(tip,tip-dir*size+side);
            painter.drawLine(tip,tip-dir*size-side);
        }
    }
    QRectF box() const {
        const double scale=std::min((width()-12.)/span,(height()-fontMetrics().height()-16.)/height_c);
        return {(width()-span*scale)/2,6.,span*scale,height_c*scale};
    }
    void probe(QMouseEvent* e) {
        const auto area=box();
        if(area.contains(e->position()))seek(std::clamp(left+span*(e->position().x()-area.left())/area.width(),0.,1.));
    }
    void mousePressEvent(QMouseEvent* e) override {if(e->button()==Qt::LeftButton)probe(e);}
    void mouseMoveEvent(QMouseEvent* e) override {if(e->buttons()&Qt::LeftButton)probe(e);}
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        if(outline_.isEmpty())return;
        const auto area=box();
        const double scale=area.width()/span;
        const auto map=QTransform::fromTranslate(area.left()-left*scale,area.center().y()).scale(scale,-scale);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if(!skin_.empty())p.setOpacity(.12);
        p.drawImage(area,field_);
        p.setOpacity(1.);
        p.save();
        p.setClipRect(area);
        if(!skin_.empty())p.setOpacity(.26);
        for(const auto& track:tracks_) {
            const auto path=map.map(track.path);
            p.setPen(QPen(QColor(10,32,55,145),1.1));
            p.drawPolyline(path);
            p.setBrush(Qt::white);
            p.setPen(QPen(QColor(0,0,0,100),.8));
            // Tracers share one scaled time base, including while scrubbing.
            for(double t=std::fmod(phase*10.,1.)*.22;t<track.time.back();t+=.22) {
                const auto j=std::upper_bound(track.time.begin(),track.time.end(),t)-track.time.begin();
                const auto f=(t-track.time[j-1])/(track.time[j]-track.time[j-1]);
                p.drawEllipse(path[j-1]*(1.-f)+path[j]*f,2.4,2.4);
            }
        }
        p.setOpacity(1.);
        p.setBrush(palette().base());
        p.setPen(QPen(palette().text().color(),1.6));
        p.drawPolygon(map.map(outline_));
        draw_loads(p,map,scale);
        p.setPen(QPen(skin_.empty()?QColor(20,35,60,195):palette().text().color(),1.2,Qt::DashLine));
        const auto x=map.map(QPointF(station,0.)).x();
        p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));
        p.translate(area.left()+16.,area.top()+28.);
        p.rotate(-std::atan2(wind_.y,wind_.x)*180./std::numbers::pi);
        for(int pass=0;pass<2;++pass) {
            p.setPen(QPen(pass?Qt::white:Qt::black,pass?2.5:5.0,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(0,0,66,0);
            p.drawLine(55,-6,66,0);
            p.drawLine(55,6,66,0);
        }
        p.restore();
        const int row=fontMetrics().height()+4;
        const int margin=std::max(fontMetrics().horizontalAdvance(low_),fontMetrics().horizontalAdvance(high_))+16;
        const QRect band(margin,height()-row/2-5,width()-2*margin,10);
        QLinearGradient colors(band.topLeft(),band.topRight());
        for(int i=0;i<5;++i)colors.setColorAt(.25*i,viewer::scalar_field_color(.25*i));
        p.fillRect(band,colors);
        p.setPen(palette().text().color());
        p.drawText(8,height()-row,margin,row,Qt::AlignVCenter|Qt::AlignLeft,low_);
        p.drawText(width()-margin-8,height()-row,margin,row,Qt::AlignVCenter|Qt::AlignRight,high_);
    }
    static bool outside(const flow::Airfoil& foil,double x,double y) {
        return x<0.||x>1.||y>foil.height(x,true)||y<foil.height(x,false);
    }
public:
    double station=.25,phase{};
    std::function<void(double)> seek;
    explicit WingView(QWidget* parent):QWidget(parent) {
        setObjectName("airfoilView");
        setMinimumWidth(440);
        setFixedHeight(302);
        setCursor(Qt::CrossCursor);
    }
    void prepare(const PanelFlow& flow) {
        const auto& foil=flow.profile();
        chord_=foil.chord_m;
        outline_.clear();
        for(const auto& s:foil.stations)outline_<<QPointF(s.x,s.upper);
        for(auto it=foil.stations.rbegin();it!=foil.stations.rend();++it)outline_<<QPointF(it->x,it->lower);
        grid_.resize(cols*rows);
        fluid_.resize(grid_.size());
        for(int j=0;j<rows;++j)for(int i=0;i<cols;++i) {
            const double x=left+(i+.5)*span/cols,y=height_c*(.5-(j+.5)/rows);
            const auto k=j*cols+i;
            fluid_[k]=outside(foil,x,y);
            if(fluid_[k])grid_[k]=flow.exterior(x,y);
        }
    }
    void trace(const PanelFlow& flow,const AirfoilResult& r) {
        tracks_.clear();
        // Integrate along the panel field, not the pixels of the colour map.
        // Midpoint steps in arc length avoid crossing a slow stagnation point.
        const auto tangent=[&](QPointF p,double& speed) {
            if(!outside(flow.profile(),p.x(),p.y()))return QPointF{};
            auto u=flow.exterior(p.x(),p.y()).at(r.wind);
            speed=u.speed();
            if(!(speed>.008))return QPointF{};
            return QPointF(u.x,u.y)/speed;
        };
        constexpr double ds=.005;
        for(int line=-14;line<=14;++line) {
            QPointF p(left,.035*line-.3*r.wind.y);
            Track track;
            track.path<<p;
            track.time.push_back(0.);
            for(int k=0;k<420&&p.x()<left+span;++k) {
                double speed{};
                const auto a=tangent(p,speed);
                if(a.isNull())break;
                const auto b=tangent(p+.5*ds*a,speed);
                if(b.isNull())break;
                p+=ds*b;
                if(!outside(flow.profile(),p.x(),p.y()))break;
                track.path<<p;
                track.time.push_back(track.time.back()+ds/speed);
            }
            if(track.path.size()>1)tracks_.push_back(std::move(track));
        }
    }
    void colour(const AirfoilResult& r,double speed,bool pressure,bool skin) {
        skin_.clear();
        if(skin)skin_=r.skin_loads(density,speed);
        wind_=r.wind;
        double lo=pressure?0.:speed,hi=lo;
        std::vector<double> values(grid_.size());
        for(std::size_t k=0;k<grid_.size();++k)if(fluid_[k]) {
            auto v=grid_[k].at(r.wind);
            values[k]=pressure?.5*density*speed*speed*v.cp():speed*v.speed();
            lo=std::min(lo,values[k]);hi=std::max(hi,values[k]);
        }
        for(int j=0;j<rows;++j)for(int i=0;i<cols;++i) {
            const auto k=j*cols+i;
            field_.setPixel(i,j,viewer::scalar_field_color(fluid_[k]?(values[k]-lo)/(hi-lo):.5).rgb());
        }
        const auto label=[&](double v){return locale().toString(v,'g',4)+(pressure?" Pa":" m/s");};
        if(skin) {
            pressure_scale_=0.;
            for(const auto& l:skin_)pressure_scale_=std::max(pressure_scale_,std::abs(l.pressure_pa));
            lo=-pressure_scale_;
            hi=pressure_scale_;
        }
        low_=label(lo);high_=label(hi);
        update();
    }
};

// A read-only study of one explicitly selected sketch. Resolve its stable
// identity only on selection. A draft never holds a pointer into undo state.
template<class Doc> bool usable(const Doc& doc,const sketcher::Sketch& sk) {
    if(sk.suppressed)return false;
    const auto& id=sk.owner_container_id.empty()?sk.id:sk.owner_container_id;
    if constexpr(requires {doc.body_history;}) {
        if(doc.reference_errors.contains(id)||doc.reference_errors.contains(sk.id))return false;
        if(const auto* body=doc.body_history.owner(id)) {
            if(body->suppressed)return false;
            const auto entry=std::ranges::find(body->entries,id,&document::PartHistoryEntry::id);
            if(entry==body->entries.end()||std::size_t(entry-body->entries.begin())>=body->cursor)return false;
        }
        const auto* feature=doc.find_container(id);
        return !feature||(!feature->suppressed&&feature->placement.reference_valid);
    } else {
        const auto* feature=doc.find_sketch_container(id);
        return feature&&!feature->suppressed&&feature->placement.reference_valid&&doc.history_visible(id);
    }
}

// Enumerate only final material outputs. Intermediate bodies may still be
// available to a Boolean operation even after removal from the visible result.
template<class Callback>
void visit_sections(const document::DocumentSession& session,Callback accept) {
    const auto& doc=session.document();
    if(doc.sections.empty()||session.calculated_boundaries().empty())return;
    const auto& packet=session.calculated_boundaries().back();
    if(!packet.calculation_errors.empty())return;
    for(const auto& section:doc.sections) {
        if(!section.placement.reference_valid||section.sketch.suppressed)continue;
        std::vector<document::SectionFrame> frames;
        try {frames=document::section_frames(section);}
        catch(const std::invalid_argument&) {continue;}
        if(frames.size()!=1)continue;
        for(const auto& key:packet.kernel_compound_bodies) {
            const auto* body=doc.body_history.find(key);
            const auto output=packet.body_outputs.find(key);
            const auto style=section.components.find(key);
            if(!body||body->suppressed||output==packet.body_outputs.end()||
               (style!=section.components.end()&&style->second.mode==2))continue;
            accept(*body,section,frames.front(),output->second.get());
        }
    }
}

class AirfoilDialog final:public ui::PropertiesSubWindow, private PlaybackControls {
    QComboBox *source_,*field_;
    QDoubleSpinBox *speed_,*angle_;
    WingView* view_;
    TimeSeriesChart* chart_;
    QLabel* summary_;
    QPushButton *save_,*export_;
    std::optional<PanelFlow> flow_;
    std::optional<AirfoilResult> result_;
    QTimer tick_;
    QElapsedTimer clock_;
    double start_{};
    const workspace::Workspace& live_;
    const std::string owner_;

    bool submit() override { return result_.has_value()&&!view_->isHidden(); }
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
        view_->update();chart_->update();
    }
    flow::Airfoil read_profile() const {
        if(!source_->currentIndex()) {
            auto sk=sketcher::Sketch::create_default();
            sketcher::set_equation(sk,{},flow::naca0012());
            return flow::sketch_airfoil(sk,1.);
        }
        const auto id=source_->currentData().toString().toStdString();
        const auto read=[&](const auto& doc) {
            const auto sk=std::ranges::find(doc.sketches,id,&sketcher::Sketch::id);
            if(sk==doc.sketches.end()||!usable(doc,*sk))throw std::invalid_argument("Unavailable sketch");
            return flow::sketch_airfoil(*sk,document::length_unit_mm(doc.document_units.at("Length")));
        };
        if(const auto* part=live_.open_part(owner_)) {
            const auto body_id=source_->currentData(Qt::UserRole+1).toString().toStdString();
            if(body_id.empty())return read(part->session.document());
            std::optional<flow::Airfoil> cut;
            visit_sections(part->session,[&](const auto& body,const auto& section,const auto& frame,const auto& output) {
                if(body.scope.id!=body_id||section.id!=id)return;
                auto curves=kernel::planar_profile(output,frame.origin,frame.horizontal,frame.vertical,frame.normal);
                const auto units=part->session.document().document_units.at("Length");
                cut=flow::section_airfoil(std::move(curves),document::length_unit_mm(units));
            });
            if(cut)return std::move(*cut);
            throw std::invalid_argument("Unavailable section");
        }
        if(const auto* assembly=live_.open_assembly(owner_))return read(assembly->session.document());
        throw std::invalid_argument("Missing source");
    }
    void refresh(bool geometry=false,bool direction=false) {
        pause();
        const auto speed=speed_->value();
        const bool pressure=field_->currentIndex()!=1;
        save_->setEnabled(!source_->currentIndex());
        QString error;
        try {
            if(geometry) {
                result_.reset();
                flow_.reset();
                flow_.emplace(read_profile());
                view_->prepare(*flow_);
            }
            if(!flow_)throw std::invalid_argument("No profile");
            if(geometry||direction||!result_) {
                result_=flow_->solve(angle_->value());
                view_->trace(*flow_,*result_);
            }
            for(const auto v:result_->tangential)
                if(std::abs(v)*speed>100.)error=tr("Reduce the speed or angle. Local air speed exceeds 100 m/s.");
        } catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"Profile: "<<e.what()<<std::endl;
            result_.reset();
            error=tr("Choose one closed airfoil without holes. Align the chord with sketch X and the sharp trailing edge to the right.");
        }
        const bool ok=error.isEmpty();
        for(auto* a:{play_,stop_})a->setEnabled(ok);
        timeline_->setEnabled(ok);
        export_->setEnabled(ok);
        view_->setVisible(ok);chart_->setVisible(ok);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(ok);
        if(!ok) {
            summary_->setText(error);
            return;
        }
        const auto& r=*result_;
        const auto& foil=flow_->profile();
        const auto num=[&](double v){return locale().toString(std::abs(v)<1.e-9?0.:v,'g',5);};
        summary_->setText(tr("Chord %1 mm    ·    Lift coefficient %2    ·    Lift per span %3 N/m")
            .arg(num(foil.chord_m*1000.),num(r.cl),num(r.lift_per_m(density,speed,foil.chord_m))));
        view_->colour(r,speed,pressure,field_->currentIndex()==2);
        chart_->duration=100.;
        chart_->unit=pressure?"Pa":"m/s";
        chart_->lines={{0,tr("Upper surface"),{}},{1,tr("Lower surface"),{}}};
        chart_->load_times.clear();
        const auto n=foil.stations.size()-1;
        for(std::size_t j=0;j<n;++j) {
            chart_->load_times.push_back(50.*(foil.stations[j].x+foil.stations[j+1].x));
            for(int i=0;i<2;++i) {
                const double v=r.tangential[i?n+j:n-j-1];
                chart_->lines[i].y.push_back(pressure?.5*density*speed*speed*(1.-v*v):speed*std::abs(v));
            }
        }
        chart_->scale();
        select(view_->station);
        frame(0.);
    }
public:
    bool write_loads(const QString& path) const {
        if(!result_||!export_->isEnabled())return false;
        QSaveFile file(path);
        if(!file.open(QIODevice::WriteOnly))return false;
        const auto loads=result_->skin_loads(density,speed_->value());
        QTextStream out(&file);
        out.setLocale(QLocale::c());
        out.setRealNumberPrecision(17);
        out<<"panel,side,alpha_deg,speed_m_s,density_kg_m3,x0_mm,y0_mm,x1_mm,y1_mm,delta_p_Pa,delta_p_MPa,Fx_N_per_m,Fy_N_per_m,Mz_LE_Nm_per_m\n";
        for(std::size_t i=0;i<loads.size();++i) {
            const auto& l=loads[i];
            out<<i+1<<','<<(i<loads.size()/2?"upper":"lower")<<','<<angle_->value()<<','<<speed_->value()<<','<<density
               <<','<<l.x0*1000<<','<<l.y0*1000<<','<<l.x1*1000<<','<<l.y1*1000
               <<','<<l.pressure_pa<<','<<l.pressure_pa*1.e-6<<','<<l.fx_n_m<<','<<l.fy_n_m<<','<<l.mz_nm_m<<'\n';
        }
        out.flush();
        return out.status()==QTextStream::Ok&&file.commit();
    }
    AirfoilDialog(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                  const QMap<QString,QString>& translations,const QString& directory)
        :PropertiesSubWindow(tr("CFD – 2D airfoil study"),parent),live_(live),owner_(live.active_document_id()) {
        setObjectName("airfoilDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({898,0});set_centered_on_show();
        auto* body=content_layout();
        auto* inputs=new QGridLayout;
        const auto field=[&](int row,int column,const QString& text,QWidget* editor,int span=1) {
            auto* name=new QLabel(text,this);
            name->setBuddy(editor);
            inputs->addWidget(name,row,column*2);
            inputs->addWidget(editor,row,column*2+1,1,span);
            inputs->setColumnStretch(2*column+1,1);
        };
        const auto spin=[&](const char* id,double value,double low,double high,const QString& unit) {
            auto* s=new ui::DecimalDoubleSpinBox(this);
            s->setObjectName(id);s->setDecimals(2);s->setRange(low,high);s->setSuffix(unit);
            s->setValue(value);s->setKeyboardTracking(false);
            return s;
        };
        source_=new QComboBox(this);
        source_->setObjectName("airfoilSource");
        source_->addItem(tr("NACA 0012 – example sketch"));
        const auto add=[&](const auto& doc) {
            for(const auto& sk:doc.sketches)if(usable(doc,sk)) {
                source_->addItem(QString::fromStdString(sk.name),QString::fromStdString(sk.id));
                if(!selection.isEmpty()&&(selection.toStdString()==sk.id||selection.toStdString()==sk.owner_container_id))
                    source_->setCurrentIndex(source_->count()-1);
            }
        };
        if(const auto* part=live.open_part(owner_)) {
            add(part->session.document());
            visit_sections(part->session,[&](const auto& body,const auto& section,const auto&,const auto&) {
                source_->addItem(QString::fromStdString(body.name+" / "+section.name),QString::fromStdString(section.id));
                const int item=source_->count()-1;
                source_->setItemData(item,QString::fromStdString(body.scope.id),Qt::UserRole+1);
                if(selection.toStdString()==section.id&&!source_->currentIndex())source_->setCurrentIndex(item);
            });
        }
        if(const auto* assembly=live.open_assembly(owner_))add(assembly->session.document());
        source_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        field(0,0,tr("Profile"),source_,3);
        save_=new QPushButton(tr("Save equation…"),this);
        save_->setObjectName("airfoilSave");
        export_=new QPushButton(tr("Export loads…"),this);
        export_->setObjectName("airfoilExport");
        export_->setToolTip(tr("Panel pressures, forces and moments per metre of span. Coordinates and moments are relative to the leading edge."));
        auto* files=new QHBoxLayout;
        files->addWidget(save_);files->addWidget(export_);
        inputs->addLayout(files,0,4,1,2);
        connect(export_,&QPushButton::clicked,this,[this,translations] {
            pause();
            const auto working=parentWidget()->property("instanceWorkingDirectory").toString();
            const auto path=save_file(this,tr("Export loads…"),QDir(working).filePath("CFD.csv"),tr("Pressure loads (*.csv)"),"csv",translations);
            if(!path.isEmpty()&&!write_loads(path))show_submission_error(tr("Cannot save pressure loads."));
        });
        connect(save_,&QPushButton::clicked,this,[this,translations,directory] {
            pause();
            const auto path=save_file(this,tr("Save equation…"),directory,tr("Curve equation (*.txt)"),"txt",translations);
            if(path.isEmpty())return;
            const auto text=curve_equation_text(flow::naca0012());
            QSaveFile file(path);
            if(!file.open(QIODevice::WriteOnly)||file.write(text)!=text.size()||!file.commit())
                show_submission_error(tr("Cannot save the curve equation."));
        });
        speed_=spin("airfoilSpeed",20.,.01,100.," m/s");
        angle_=spin("airfoilAngle",5.,-15.,15.,"°");
        field_=new QComboBox(this);
        field_->setObjectName("airfoilField");
        field_->addItems({tr("Pressure difference")+" Δp",tr("Speed"),tr("Skin pressure")});
        field(1,0,tr("Air speed"),speed_);
        field(1,1,tr("Angle of attack"),angle_);
        field(1,2,tr("Field"),field_);
        body->addLayout(inputs);
        summary_=new QLabel(this);
        summary_->setObjectName("airfoilSummary");
        summary_->setWordWrap(true);
        body->addWidget(summary_);
        view_=new WingView(this);
        body->addWidget(view_);
        chart_=new TimeSeriesChart(this);
        chart_->setObjectName("airfoilChart");
        chart_->axis_label="x/c [%]";
        chart_->setFixedHeight(8*fontMetrics().height()+34);
        chart_->seek=[this](double x){select(x/100.);};
        view_->seek=[this](double x){select(x);};
        body->addWidget(chart_);
        for(QWidget* plot:std::array<QWidget*,2>{view_,chart_}) {
            auto policy=plot->sizePolicy();policy.setRetainSizeWhenHidden(true);plot->setSizePolicy(policy);
        }
        auto* note=new QLabel(tr("Steady inviscid air, ρ = %1 kg/m³. Δp relative to the free stream. No separation or stall prediction. Playback is illustrative.").arg(locale().toString(density)),this);
        note->setWordWrap(true);body->addWidget(note);
        add_playback(this,body,"airfoil");
        connect(source_,&QComboBox::currentIndexChanged,this,[this]{refresh(true);});
        connect(field_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        connect(speed_,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});
        connect(angle_,&QDoubleSpinBox::valueChanged,this,[this]{refresh(false,true);});
        connect(play_,&QAction::triggered,this,[this] {
            start_=view_->phase;clock_.start();tick_.start(33);frame(start_);
        });
        connect(&tick_,&QTimer::timeout,this,[this]{frame(std::fmod(start_+clock_.elapsed()/(cycle*1000.),1.));});
        connect(pause_,&QAction::triggered,this,[this]{pause();});
        connect(stop_,&QAction::triggered,this,[this]{tick_.stop();frame(0.);});
        connect(timeline_,&QSlider::valueChanged,this,[this](int v){tick_.stop();frame(v/1000.);});
        refresh(true);
    }
};
} // namespace

QDialog* create_airfoil_dialog(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                               const QMap<QString,QString>& translations,const QString& directory) {
    return new AirfoilDialog(parent,live,selection,translations,directory);
}

#include "airfoil_ui_verification.inc"
} // namespace zima::app
