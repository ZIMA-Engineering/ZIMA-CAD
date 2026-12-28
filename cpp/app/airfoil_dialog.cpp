#include "airfoil_dialog.hpp"
#include "simulation_analysis.hpp"
#include <zima/simulation/result.hpp>
#include "model_tree.hpp"
#include "finite_wing_dialog.hpp"
#include "air_source_placement.hpp"
#include <QTabWidget>
#include <QSpinBox>
#include "tunnel_air_mesh.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <sstream>
#include <zima/flow/wind_tunnel.hpp>
#include <zima/viewer/shading.hpp>
#include <set>
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/flow/air_properties.hpp>
#include <zima/flow/finite_wing.hpp>
#include <QWheelEvent>
#include <QQuaternion>
#include "airfoil_fem.hpp"
#include "airfoil_mesh.hpp"
#include <QCheckBox>
#include <QTreeWidget>
#include <QMenu>
#include "fem_task_progress.hpp"
#include <zima/ui/background_task.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <atomic>
#include "application_settings.hpp"
#include "equation_curve_dialog.hpp"
#include "playback_controls.hpp"
#include "time_series_chart.hpp"
#include <zima/document/physical_properties.hpp>
#include <zima/document/body_origin_attachment.hpp>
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
    void colour(const AirfoilResult& r,double speed,bool pressure,bool skin,bool temperature,flow::Air air) {
        const auto density=air.density();
        skin_.clear();
        if(skin)skin_=r.skin_loads(density,speed);
        wind_=r.wind;
        double lo=temperature?air.static_C(speed,speed):pressure?0.:speed,hi=lo;
        std::vector<double> values(grid_.size());
        for(std::size_t k=0;k<grid_.size();++k)if(fluid_[k]) {
            auto v=grid_[k].at(r.wind);
            values[k]=temperature?air.static_C(speed,speed*v.speed()):pressure?air.dynamic_pressure(speed)*v.cp():speed*v.speed();
            lo=std::min(lo,values[k]);hi=std::max(hi,values[k]);
        }
        for(int j=0;j<rows;++j)for(int i=0;i<cols;++i) {
            const auto k=j*cols+i;
            field_.setPixel(i,j,viewer::scalar_field_color(fluid_[k]&&hi>lo?(values[k]-lo)/(hi-lo):.5).rgb());
        }
        const auto label=[&](double v){return temperature?locale().toString(v,'f',3)+" °C":locale().toString(v,'g',4)+(pressure?" Pa":" m/s");};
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

// Export the local FEM coordinates and fields together so the loaded mesh
// can be inspected independently (e.g. Warp By Vector in ParaView).
bool save_airfoil_vtu(const AirfoilFemResult& r,const QString& path) {
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly))return false;
    QTextStream out(&file);
    out.setLocale(QLocale::c());
    out.setRealNumberPrecision(17);
    out<<"<?xml version=\"1.0\"?>\n<VTKFile type=\"UnstructuredGrid\" version=\"0.1\" byte_order=\"LittleEndian\">\n"
        "<UnstructuredGrid>\n<Piece NumberOfPoints=\""<<r.nodes_mm.size()<<"\" NumberOfCells=\""<<r.tetrahedra.size()<<"\">\n";
    const auto vectors=[&](const char* name,const std::vector<kernel::Vec3>& values) {
        out<<"<DataArray type=\"Float64\" Name=\""<<name<<"\" NumberOfComponents=\"3\" format=\"ascii\">\n";
        for(auto p:values)out<<p.x<<' '<<p.y<<' '<<p.z<<'\n';
        out<<"</DataArray>\n";
    };
    out<<"<PointData Vectors=\"displacement_mm\">\n";
    vectors("displacement_mm",r.solution.displacement);
    vectors("pressure_load_N",r.loads_N);
    vectors("reaction_N",r.solution.reaction);
    out<<"</PointData>\n<CellData Scalars=\"von_Mises_MPa\">\n"
        "<DataArray type=\"Float64\" Name=\"von_Mises_MPa\" format=\"ascii\">\n";
    for(double stress:r.solution.element_von_mises_MPa)out<<stress<<'\n';
    out<<"</DataArray>\n</CellData>\n<Points>\n";
    vectors("coordinates_mm",r.nodes_mm);
    out<<"</Points>\n<Cells>\n<DataArray type=\"Int32\" Name=\"connectivity\" format=\"ascii\">\n";
    for(const auto& t:r.tetrahedra)out<<t[0]<<' '<<t[1]<<' '<<t[2]<<' '<<t[3]<<'\n';
    out<<"</DataArray>\n<DataArray type=\"Int32\" Name=\"offsets\" format=\"ascii\">\n";
    for(std::size_t i=1;i<=r.tetrahedra.size();++i)out<<4*i<<'\n';
    out<<"</DataArray>\n<DataArray type=\"UInt8\" Name=\"types\" format=\"ascii\">\n";
    for(std::size_t i=0;i<r.tetrahedra.size();++i)out<<"10\n";
    out<<"</DataArray>\n</Cells>\n</Piece>\n</UnstructuredGrid>\n</VTKFile>\n";
    out.flush();
    return out.status()==QTextStream::Ok&&file.commit();
}

class AirfoilSource {
protected:
    const workspace::Workspace& live_;
    const std::string owner_;

    std::shared_ptr<AirfoilMeshTarget> target_;
    std::optional<document::SectionFrame> source_frame_;
    QComboBox* source_;
    AirfoilSource(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                  std::shared_ptr<AirfoilMeshTarget> target={})
        :live_(live),owner_(live.active_document_id()),target_(std::move(target)) {
        source_=new QComboBox(parent);
        source_->setObjectName("airfoilSource");
        source_->addItem(QObject::tr("NACA 0012 – example sketch"));
        const auto add=[&](const auto& doc) {
            for(const auto& sk:doc.sketches)if(usable(doc,sk)) {
                source_->addItem(QString::fromStdString(sk.name),QString::fromStdString(sk.id));
                if(!selection.isEmpty()&&(selection.toStdString()==sk.id||selection.toStdString()==sk.owner_container_id))
                    source_->setCurrentIndex(source_->count()-1);
            }
        };
        if(const auto* part=live.open_part(owner_)) {
            const auto& doc=part->session.document();
            add(doc);
            if(const auto* stock=target_?doc.body_history.find(target_->source_id):nullptr) {
                for(int i=1;i<source_->count();++i) {
                    const auto id=source_->itemData(i).toString().toStdString();
                    const auto sk=std::ranges::find(doc.sketches,id,&sketcher::Sketch::id);
                    if(sk!=doc.sketches.end()&&std::ranges::any_of(stock->entries,[&](const auto& entry) {
                        return entry.id==id||entry.id==sk->owner_container_id;
                    }))source_->setItemData(i,true,Qt::UserRole+2);
                }
            }
            visit_sections(part->session,[&](const auto& body,const auto& section,const auto&,const auto&) {
                source_->addItem(QObject::tr("Section – %1 / %2").arg(QString::fromStdString(body.name),QString::fromStdString(section.name)),QString::fromStdString(section.id));
                const int item=source_->count()-1;
                source_->setItemData(item,QString::fromStdString(body.scope.id),Qt::UserRole+1);
                if(selection.toStdString()==section.id&&!source_->currentIndex())source_->setCurrentIndex(item);
            });
        }
        if(const auto* assembly=live.open_assembly(owner_))add(assembly->session.document());
        source_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    }
    flow::Airfoil read_profile() {
        source_frame_.reset();
        if(source_->currentIndex()<0)throw std::invalid_argument("No profile selected");
        if(!source_->currentData().isValid()) {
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
            const auto& doc=part->session.document();
            const bool compatible=target_&&document::length_unit_mm(doc.document_units.at("Length"))==1.;
            if(body_id.empty()) {
                auto foil=read(doc);
                if(compatible&&source_->currentData(Qt::UserRole+2).toBool()) {
                    const auto sk=std::ranges::find(doc.sketches,id,&sketcher::Sketch::id);
                    source_frame_=document::SectionFrame{sk->world_point(0.,0.),sk->x_axis(),sk->y_axis(),sk->normal()};
                }
                return foil;
            }
            std::optional<flow::Airfoil> cut;
            visit_sections(part->session,[&](const auto& body,const auto& section,const auto& frame,const auto& output) {
                if(body.scope.id!=body_id||section.id!=id)return;
                if(compatible&&body_id==target_->source_id)source_frame_=frame;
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
};

#include "air_controls.inc"
#include "flow_solid_view.inc"
#include "finite_wing_dialog.inc"
#include "tunnel_flow_view.inc"
#include "wind_tunnel_dialog.inc"

class AirfoilDialog final:public ui::PropertiesSubWindow, private PlaybackControls, private AirfoilSource {
    QComboBox* field_;
    AirControls* air_;
    double density{};
    QDoubleSpinBox *speed_,*angle_;
    WingView* view_;
    TimeSeriesChart* chart_;
    QLabel* summary_;
    QPushButton *save_,*export_,*fem_,*solve_,*vtu_;
    QWidget *playback_,*structure_;
    QDoubleSpinBox *span_,*young_,*poisson_;
    QComboBox* resolution_;
    QLabel *note_,*balance_,*assumptions_;
    TimeSeriesChart* deflection_;
    std::optional<AirfoilFemResult> response_;
    std::atomic_bool stop_solve_{};
    bool solving_{};
    std::optional<FemElasticMaterial> part_material_;
    bool manual_material_{};
    std::optional<PanelFlow> flow_;
    std::optional<AirfoilResult> result_;
    QTimer tick_;
    QElapsedTimer clock_;
    double start_{};
    QCheckBox* existing_{};
    QWidget* temporary_{};
    bool use_mesh() const {return fem_->isChecked()&&existing_->isChecked();}
    bool submit() override {
        if(!result_||view_->isHidden()||solving_)return false;
        setProperty("transferToFem",use_mesh());
        if(!use_mesh())return true;
        if(!target_->current()) {
            show_submission_error(tr("FEM inputs changed. Repeat the operation."));
            return false;
        }
        if(!source_frame_) {
            show_submission_error(tr("Select a sketch or section of the meshed Body in a millimetre Part."));
            return false;
        }
        auto frame=*source_frame_;
        const auto [u,v]=flow_->profile().leading_edge_mm;
        const auto& h=frame.horizontal;
        const auto& y=frame.vertical;
        frame.origin.x+=u*h.x+v*y.x;
        frame.origin.y+=u*h.y+v*y.y;
        frame.origin.z+=u*h.z+v*y.z;
        try {
            auto load=ui::run_background_task([mesh=target_->mesh,frame,result=*result_,speed=speed_->value(),density=density] {
                return map_airfoil_pressure(*mesh,frame,result,density,speed);
            });
            if(!target_->current()) {
                show_submission_error(tr("FEM inputs changed. Repeat the operation."));
                return false;
            }
            load.angle=angle_->value();
            air_->store(load);
            load.profile_id=source_->currentData().toString().toStdString();
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))
                std::cout<<"Mapped "<<load.forces_N.size()<<" nodes, "<<target_->mesh->tetrahedra.size()<<" cells, "
                         <<load.span_mm<<" mm at "<<load.angle<<" deg, F (N) "<<load.force_N.x<<", "<<load.force_N.y
                         <<", "<<load.force_N.z<<", M (Nm) "<<load.moment_Nm.x<<", "<<load.moment_Nm.y<<", "<<load.moment_Nm.z<<std::endl;
            target_->pending=std::move(load);
            return true;
        }catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"Pressure transfer: "<<e.what()<<std::endl;
            show_submission_error(tr("Pressure transfer failed. The mesh must match a straight solid wing of constant section with flat ends."));
            return false;
        }
    }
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
    void show_fem() {
        const bool active=fem_->isChecked();
        const bool ready=active&&!use_mesh()&&response_.has_value();
        temporary_->setVisible(!use_mesh());
        const bool ok=export_->isEnabled();
        structure_->setVisible(active);
        playback_->setVisible(!active);
        note_->setVisible(!active);
        solve_->setEnabled(ok&&!ready);
        vtu_->setEnabled(ready);
        auto policy=chart_->sizePolicy();policy.setRetainSizeWhenHidden(!ready);chart_->setSizePolicy(policy);
        chart_->setVisible(ok&&!ready);
        deflection_->setVisible(ready);
        view_->setFixedHeight(active?226:302);
    }
    void invalidate_fem() {
        show_submission_error({});
        response_.reset();
        deflection_->lines.clear();
        const auto origin=manual_material_?tr("Custom material"):part_material_?tr("Part material"):tr("Example material");
        assumptions_->setText(tr("Constant solid section, fixed at z = 0. The pressure profile repeats along +Z. %1.").arg(origin));
        balance_->setText(tr("Solve FEM to see root reactions and edge displacements. The temporary mesh is separate from the CAD model."));
        if(use_mesh()) {
            assumptions_->setText(tr("The 2D pressure repeats along the span. OK replaces the CFD load and solves with the existing supports and other loads."));
            balance_->setText(source_frame_?tr("Pressure stays on this mesh until removed or remeshed. It is not saved in the Part."):
                tr("Select a sketch or section of the meshed Body in a millimetre Part."));
        }
        show_fem();
    }
    void solve_wing() {
        if(solving_) {stop_solve_=true;return;}
        if(!result_||!export_->isEnabled()||response_)return;
        pause();
        const auto speed=speed_->value(),span=span_->value();
        const unsigned layers=2+resolution_->currentIndex();
        const auto material=part_material_&&!manual_material_?*part_material_:FemElasticMaterial{young_->value(),poisson_->value()};
        solving_=true;
        stop_solve_=false;
        solve_->setText(tr("Stop"));
        balance_->setText(tr("FEM: assembling the system…"));
        try {
            FemTaskProgress progress([this](const FemProgress& p){balance_->setText(FemTaskProgress::message(p));});
            response_=ui::run_background_task([flow=*result_,speed,span,material,layers,density=density,report=progress.callback(),stop=&stop_solve_] {
                return solve_airfoil_fem(flow,density,speed,span,material,8*layers,layers,
                    [&](const FemProgress& p) {
                        if(stop->load())throw std::runtime_error("Cancelled");
                        report(p);
                    });
            },nullptr,solve_);
        }catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"Airfoil FEM: "<<e.what()<<std::endl;
            balance_->setText(tr("FEM failed. Check the section, span and material. A solution must converge and balance the pressure loads."));
        }
        solving_=false;
        solve_->setText(tr("Solve FEM"));
        if(stop_solve_) {invalidate_fem();return;}
        if(!response_)return;
        const auto& r=*response_;
        const auto& s=r.solution;
        const auto num=[&](double v){return locale().toString(std::abs(v)<1.e-9?0.:v,'g',5);};
        balance_->setText(tr("Root reactions   Fx %1 N   Fy %2 N   Mx %3 N·m   My %4 N·m   Mz %5 N·m")
            .arg(num(r.reaction_N.x),num(r.reaction_N.y),num(r.reaction_moment_Nm.x),
                num(r.reaction_moment_Nm.y),num(r.reaction_moment_Nm.z))+"\n"+
            tr("%1 tetrahedra   ·   Max displacement %2 µm   ·   Max von Mises %3 MPa   ·   Check mesh sensitivity.")
                .arg(locale().toString(qulonglong(r.tetrahedra.size())),num(s.maximum_displacement_mm*1000.),num(s.maximum_von_mises_MPa)));
        deflection_->lines={{0,tr("Leading edge – Y displacement"),{}},{1,tr("Trailing edge – Y displacement"),{}}};
        deflection_->unit="µm";
        deflection_->axis_label="z [mm]";
        deflection_->duration=span;
        deflection_->time=span;
        const auto stride=r.nodes_per_section;
        for(std::size_t i=0;i<r.nodes_mm.size();i+=stride) {
            deflection_->lines[0].y.push_back(s.displacement[i].y*1000.);
            deflection_->lines[1].y.push_back(s.displacement[i+stride-1].y*1000.);
        }
        deflection_->scale();
        show_fem();
    }
    void refresh(bool geometry=false,bool direction=false,bool display_only=false) {
        pause();
        const auto speed=speed_->value();
        const bool temperature=field_->currentIndex()==3;
        const bool pressure=field_->currentIndex()==0||field_->currentIndex()==2;
        const auto air=air_->state();
        density=air.density();
        note_->setText(temperature?tr("Static air temperature outside the boundary layer. This is not the skin temperature."):
            tr("Steady inviscid air, ρ = %1 kg/m³. Δp relative to the free stream. No separation or stall prediction. Playback is illustrative.").arg(locale().toString(density)));
        save_->setEnabled(source_->currentIndex()>=0&&!source_->currentData().isValid());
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
                if(!air.low_speed(v*speed))error=tr("Reduce the speed or angle. Limit: 100 m/s and Mach 0.3.");
        } catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"Profile: "<<e.what()<<std::endl;
            result_.reset();
            error=tr("Choose one closed airfoil without holes. Align the chord with sketch X and the sharp trailing edge to the right.");
        }
        air_->report(speed,flow_?flow_->profile().chord_m:0.);
        const bool ok=error.isEmpty();
        for(auto* a:{play_,stop_})a->setEnabled(ok);
        timeline_->setEnabled(ok);
        export_->setEnabled(ok);
        view_->setVisible(ok);
        if(geometry) {
            part_material_.reset();
            manual_material_=false;
            if(source_->currentData().isValid()&&live_.open_part(owner_)) {
                const auto m=fem_elastic_material(workspace::material_data(live_,owner_));
                if(m.young_MPa>=young_->minimum()&&m.young_MPa<=young_->maximum()&&
                   m.poisson>=poisson_->minimum()&&m.poisson<=poisson_->maximum())part_material_=m;
            }
            const QSignalBlocker e(young_),nu(poisson_);
            young_->setValue(part_material_?part_material_->young_MPa:70000.);
            poisson_->setValue(part_material_?part_material_->poisson:.33);
        }
        if(display_only)show_fem();
        else invalidate_fem();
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
        view_->colour(r,speed,pressure,field_->currentIndex()==2,temperature,air);
        chart_->duration=100.;
        chart_->unit=temperature?"°C":pressure?"Pa":"m/s";
        chart_->lines={{0,tr("Upper surface"),{}},{1,tr("Lower surface"),{}}};
        chart_->load_times.clear();
        const auto n=foil.stations.size()-1;
        for(std::size_t j=0;j<n;++j) {
            chart_->load_times.push_back(50.*(foil.stations[j].x+foil.stations[j+1].x));
            for(int i=0;i<2;++i) {
                const double v=r.tangential[i?n+j:n-j-1];
                chart_->lines[i].y.push_back(temperature?air.static_C(speed,speed*v):pressure?air.dynamic_pressure(speed)*(1.-v*v):speed*std::abs(v));
            }
        }
        chart_->scale();
        select(view_->station);
        frame(0.);
    }
public:
    bool write_vtu(const QString& path) const {
        return response_&&save_airfoil_vtu(*response_,path);
    }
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
                  const QMap<QString,QString>& translations,const QString& directory,std::shared_ptr<AirfoilMeshTarget> target,bool legacy_example)
        :PropertiesSubWindow(tr("CFD – 2D airfoil study"),parent),AirfoilSource(this,live,selection,std::move(target)) {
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
        field(0,0,tr("Profile"),source_,3);
        // Preserve a selected source, otherwise prefer a real section.
        // AirfoilSource also serves the legacy finite-wing editor.
        if(!source_->currentIndex()) {
            for(int i=1;i<source_->count();++i)if(source_->itemData(i,Qt::UserRole+1).isValid()) {
                source_->setCurrentIndex(i);
                break;
            }
        }
        save_=new QPushButton(tr("Save equation…"),this);
        save_->setObjectName("airfoilSave");
        if(!legacy_example) {
            source_->removeItem(0);
            source_->setPlaceholderText(tr("Missing CFD source"));
            save_->hide();
        }
        export_=new QPushButton(tr("Export loads…"),this);
        export_->setObjectName("airfoilExport");
        export_->setToolTip(tr("Panel pressures, forces and moments per metre of span. Coordinates and moments are relative to the leading edge."));
        auto* files=new QHBoxLayout;
        fem_=new QPushButton(tr("CFD → FEM"),this);
        fem_->setObjectName("airfoilFem");
        fem_->setCheckable(true);fem_->setAutoDefault(false);
        fem_->setToolTip(target_?tr("Use existing FEM mesh – %1").arg(QString::fromStdString(target_->name)):
            tr("Transfer the current pressure to a temporary solid cantilever with this section. The CAD model stays unchanged."));
        files->addWidget(save_);files->addWidget(export_);files->addWidget(fem_);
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
        field_->addItems({tr("Pressure difference")+" Δp",tr("Speed"),tr("Skin pressure"),tr("Air temperature")});
        field(1,0,tr("Air speed"),speed_);
        field(1,1,tr("Angle of attack"),angle_);
        field(1,2,tr("Field"),field_);
        body->addLayout(inputs);
        air_=new AirControls(this,[this]{refresh();});
        body->addWidget(air_);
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
        deflection_=new TimeSeriesChart(this);
        deflection_->setObjectName("airfoilDeflection");
        deflection_->setFixedHeight(chart_->height());
        deflection_->seek=[this](double station){deflection_->time=station;deflection_->update();};
        body->addWidget(deflection_);
        note_=new QLabel(this);
        note_->setWordWrap(true);body->addWidget(note_);
        playback_=new QWidget(this);
        auto* transport=new QVBoxLayout(playback_);
        transport->setContentsMargins(0,0,0,0);
        add_playback(playback_,transport,"airfoil");
        body->addWidget(playback_);
        structure_=new QWidget(this);
        auto* panel=new QVBoxLayout(structure_);
        existing_=new QCheckBox(structure_);
        existing_->setObjectName("airfoilExistingMesh");
        existing_->setVisible(bool(target_));
        if(target_)existing_->setText(tr("Use existing FEM mesh – %1").arg(QString::fromStdString(target_->name)));
        panel->addWidget(existing_);
        temporary_=new QWidget(structure_);
        panel->setContentsMargins(0,0,0,0);
        auto* row=new QHBoxLayout;
        const auto add_field=[&](const QString& name,QWidget* box,const QString& hint) {
            auto* label=new QLabel(name,structure_);
            label->setBuddy(box);
            label->setToolTip(hint);box->setToolTip(hint);
            row->addWidget(label);row->addWidget(box,1);
        };
        span_=spin("airfoilSpan",500.,.01,1000000.," mm");
        young_=spin("airfoilYoung",70000.,.01,10000000.," MPa");
        young_->setDecimals(4);
        poisson_=spin("airfoilPoisson",.33,-1.,.5,{});
        poisson_->setDecimals(5);poisson_->setRange(-.99999,.49999);poisson_->setSingleStep(.01);
        resolution_=new QComboBox(structure_);
        resolution_->setObjectName("airfoilResolution");
        resolution_->addItems({"16 × 4","24 × 6","32 × 8"});
        add_field(tr("Span"),span_,tr("Distance from the fixed root to the free tip along local +Z."));
        add_field("E",young_,tr("Young’s modulus"));
        add_field("ν",poisson_,tr("Poisson’s ratio"));
        add_field(tr("Mesh"),resolution_,tr("Divisions along the span × maximum layers through the thickness."));
        solve_=new QPushButton(tr("Solve FEM"),structure_);
        solve_->setObjectName("airfoilSolve");
        solve_->setAutoDefault(false);
        vtu_=new QPushButton(tr("Export VTU…"),structure_);
        vtu_->setObjectName("airfoilVtu");vtu_->setAutoDefault(false);
        row->addWidget(solve_);row->addWidget(vtu_);
        assumptions_=new QLabel(structure_);
        assumptions_->setObjectName("airfoilAssumptions");
        assumptions_->setWordWrap(true);
        panel->addWidget(assumptions_);
        temporary_->setLayout(row);
        row->setContentsMargins(0,0,0,0);
        panel->addWidget(temporary_);
        balance_=new QLabel(structure_);
        balance_->setObjectName("airfoilBalance");
        balance_->setWordWrap(true);
        balance_->setMinimumHeight(2*fontMetrics().lineSpacing()+4);
        panel->addWidget(balance_);
        body->addWidget(structure_);
        connect(existing_,&QCheckBox::toggled,this,[this](bool on) {
            if(on&&!source_frame_) {
                int i=source_->findData(QString::fromStdString(target_->source_id),Qt::UserRole+1);
                if(i<0)i=source_->findData(true,Qt::UserRole+2);
                if(i>=0)source_->setCurrentIndex(i);
            }
            invalidate_fem();
        });
        connect(fem_,&QPushButton::toggled,this,[this](bool on) {
            pause();
            if(on)field_->setCurrentIndex(2);
            if(existing_->isChecked())invalidate_fem();
            else show_fem();
        });
        connect(solve_,&QPushButton::clicked,this,[this]{solve_wing();});
        connect(vtu_,&QPushButton::clicked,this,[this,translations] {
            const auto working=parentWidget()->property("instanceWorkingDirectory").toString();
            const auto path=save_file(this,tr("Export VTU…"),QDir(working).filePath("CFD-FEM.vtu"),tr("ParaView mesh (*.vtu)"),"vtu",translations);
            if(!path.isEmpty()&&!write_vtu(path))show_submission_error(tr("Cannot save FEM results."));
        });
        connect(span_,&QDoubleSpinBox::valueChanged,this,[this]{invalidate_fem();});
        for(auto* s:{young_,poisson_})
            connect(s,&QDoubleSpinBox::valueChanged,this,[this]{manual_material_=true;invalidate_fem();});
        connect(resolution_,&QComboBox::currentIndexChanged,this,[this]{invalidate_fem();});
        connect(source_,&QComboBox::currentIndexChanged,this,[this]{refresh(true);});
        connect(field_,&QComboBox::currentIndexChanged,this,[this]{refresh(false,false,true);});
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
        if(target_&&target_->from_fem) {
            if(const auto& previous=target_->previous) {
                air_->restore(*previous);
                speed_->setValue(previous->speed);
                angle_->setValue(previous->angle);
                for(int i=0;i<source_->count();++i)
                    if(source_->itemData(i).toString().toStdString()==previous->profile_id&&
                        (source_->itemData(i,Qt::UserRole+2).toBool()||
                         source_->itemData(i,Qt::UserRole+1).toString().toStdString()==target_->source_id)) {
                        source_->setCurrentIndex(i);
                        break;
                    }
            }
            fem_->setChecked(true);
            existing_->setChecked(true);
        }
    }
};
} // namespace

#include "simulation_analysis.inc"

bool tunnel_result_requested(QDialog* dialog) {
    return dynamic_cast<WindTunnelDialog*>(dialog)&&dialog->property("publishFlow").toBool();
}

void display_tunnel_result(QDialog* dialog,viewer::MeshView& view) {
    if(auto* tunnel=dynamic_cast<WindTunnelDialog*>(dialog))tunnel->publish(view);
}

QDialog* create_wind_tunnel_dialog(QWidget* parent,viewer::MeshView& view,const workspace::Workspace& live,const QString& selection,
                                  const QString& path,const QMap<QString,QString>& translations,bool external,const std::string& frame) {
    return new WindTunnelDialog(parent,view,live,selection,path,translations,external,frame);
}

QDialog* create_finite_wing_dialog(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                                  const QMap<QString,QString>& translations) {
    return new FiniteWingDialog(parent,live,selection,translations);
}

QDialog* create_airfoil_dialog(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                               const QMap<QString,QString>& translations,const QString& directory,
                               std::shared_ptr<AirfoilMeshTarget> target,bool legacy_example) {
    return new AirfoilDialog(parent,live,selection,translations,directory,std::move(target),legacy_example);
}

#include "airfoil_ui_verification.inc"
} // namespace zima::app
