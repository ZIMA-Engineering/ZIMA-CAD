// Orthographic view of the study wing, built from the same root stations
// and chord distribution as the lifting line. The display mesh never feeds
// the section or load calculations.
class FiniteWingView final:public QWidget {
public:
    static constexpr int strips=128;
private:
    static constexpr double initial_yaw=.29,initial_pitch=.72;
    double yaw_=initial_yaw,pitch_=initial_pitch,zoom_=1.,fraction_=.25;
    QPointF last_;
    flow::Airfoil foil_;
    double span_{},low_{},high_{};
    bool elliptical_{};
    std::array<double,strips+1> eta_;
    std::vector<double> values_;
    int field_{};
    double incidence_{};
    QString label_,unit_;
    QImage cache_;
    struct Point { double x,y,depth; };
    struct Camera {
        double sy,cy,sp,cp;
        Point operator()(double x,double y,double z) const {
            const double axial=cy*x+sy*z;
            return {cy*z-sy*x,-cp*y-sp*axial,sp*y-cp*axial};
        }
    };
    void invalidate() {cache_={};update();}
    double chord(double eta) const {
        return foil_.chord_m*(elliptical_?std::sqrt(std::max(0.,1.-eta*eta)):1.);
    }
    void render() {
        const double ratio=std::max(2.,devicePixelRatioF());
        cache_=QImage(size()*ratio,QImage::Format_ARGB32_Premultiplied);
        cache_.fill(Qt::transparent);
        const int w=cache_.width(),h=cache_.height();
        const Camera camera{std::sin(yaw_),std::cos(yaw_),std::sin(pitch_),std::cos(pitch_)};
        const auto& stations=foil_.stations;
        const auto count=stations.size();
        double left=0.,right=0.,top=0.,bottom=0.;
        std::vector<Point> mesh;
        mesh.reserve(2*(strips+1)*count);
        for(int i=0;i<=strips;++i) {
            const double eta=eta_[i],c=chord(eta);
            for(const auto& s:stations)for(const auto y:{s.upper,s.lower}) {
                auto p=camera((s.x-.25)*c,y*c,eta*span_*.5);
                left=std::min(left,p.x);right=std::max(right,p.x);
                top=std::min(top,p.y);bottom=std::max(bottom,p.y);
                mesh.push_back(p);
            }
        }
        const double scale=zoom_*std::min(.91*w/(right-left),.77*h/(bottom-top));
        const auto screen=[&](Point p) {
            return Point{w*.5+(p.x-.5*(left+right))*scale,h*.52+(p.y-.5*(top+bottom))*scale,p.depth*scale};
        };
        for(auto& p:mesh)p=screen(p);
        // Depth testing keeps the two skins and the end caps in the right
        // order even when looking along the span or from below.
        std::vector<float> depth(std::size_t(w)*h,-std::numeric_limits<float>::infinity());
        std::array<QColor,512> palette;
        for(int i=0;i<512;++i)palette[i]=viewer::scalar_field_color(i/511.);
        const auto triangle=[&](Point a,Point b,Point c,double start,double end,bool second) {
            const double dx=b.x-a.x,dy=b.y-a.y,dz=b.depth-a.depth;
            const double ex=c.x-a.x,ey=c.y-a.y,ez=c.depth-a.depth;
            const double det=dx*ey-dy*ex;
            if(std::abs(det)<1.e-10)return;
            const double nx=dy*ez-dz*ey,ny=dz*ex-dx*ez;
            const double light=.55+.45*std::abs(.36*nx+.4*ny+.84*det)/std::sqrt(nx*nx+ny*ny+det*det);

            const int xmax=std::min(w-1,int(std::max({a.x,b.x,c.x})));
            const int ymax=std::min(h-1,int(std::max({a.y,b.y,c.y})));
            const int xmin=std::max(0,int(std::min({a.x,b.x,c.x})));
            for(int y=std::max(0,int(std::min({a.y,b.y,c.y})));y<=ymax;++y) {
                auto* pixels=reinterpret_cast<QRgb*>(cache_.scanLine(y));
                for(int x=xmin;x<=xmax;++x) {
                    const double u=((x-a.x)*ey-(y-a.y)*ex)/det;
                    const double v=(dx*(y-a.y)-dy*(x-a.x))/det;
                    if(u< -1.e-9||v< -1.e-9||u+v>1.+1.e-9)continue;
                    const auto d=float(a.depth+u*dz+v*ez);
                    auto& z=depth[std::size_t(y)*w+x];
                    if(d<=z)continue;
                    z=d;
                    const auto color=start<0.?QColor(149,158,168):
                        palette[std::clamp(int(start+(end-start)*(second?u+v:v)+.5),0,511)];
                    pixels[x]=qRgb(int(light*color.red()),int(light*color.green()),int(light*color.blue()));
                }
            }
        };
        const auto quad=[&](std::size_t a,std::size_t b,std::size_t stride,double start,double end) {
            triangle(mesh[a],mesh[b],mesh[b+stride],start,end,false);
            triangle(mesh[a],mesh[a+stride],mesh[b+stride],start,end,true);
        };
        const auto n=count-1;
        const auto color=[&](int i,std::size_t panel) {
            const double value=values_[field_?i*2*n+panel:i];
            return high_>low_?511.*(value-low_)/(high_-low_):255.;
        };
        for(int i=0;i<=strips;++i) {
            for(std::size_t j=0;j<n;++j) {
                const auto k=2*(i*count+j);
                if(i<strips) {
                    // The upper panels run from the trailing edge to the nose.
                    quad(k,k+2,2*count,color(i,n-1-j),color(i+1,n-1-j));
                    quad(k+1,k+3,2*count,color(i,n+j),color(i+1,n+j));
                }
                // The end plate has no corresponding pressure sample.
                if(!elliptical_&&(!i||i==strips))quad(k,k+2,1,field_?-1.:color(i,0),field_?-1.:color(i,0));
            }
        }
        QPainter p(&cache_);
        p.setRenderHint(QPainter::Antialiasing);
        const auto pos=[&](double eta,double x,double y) {
            const auto c=chord(eta);
            const auto v=screen(camera((x-.25)*c,y*c,eta*span_*.5));
            return QPointF(v.x,v.y);
        };
        for(double eta:{-fraction_,fraction_}) {
            QPolygonF path;
            for(auto& s:stations)path<<pos(eta,s.x,s.upper);
            for(auto i=stations.rbegin();i!=stations.rend();++i)path<<pos(eta,i->x,i->lower);
            p.setPen(QPen(QColor(0,0,0,175),3.2*ratio));p.drawPolyline(path);
            p.setPen(QPen(Qt::white,1.35*ratio));p.drawPolyline(path);
        }
        // The flow vector is projected with the wing, including incidence.
        const auto direction=camera(std::cos(incidence_),std::sin(incidence_),0.);
        const QPointF delta(direction.x,direction.y);
        const QPointF origin(55.*ratio,.40*h),end=origin+delta*43.*ratio;
        if(std::hypot(delta.x(),delta.y())>.12) {
            for(int pass=0;pass<2;++pass) {
                p.setPen(QPen(pass?Qt::white:Qt::black,(pass?2.:4.)*ratio,Qt::SolidLine,Qt::RoundCap));
                p.drawLine(origin-delta*43.*ratio,end);
                for(double side:{-1.,1.})
                    p.drawLine(end,end-delta*12.*ratio+QPointF(delta.y(),-delta.x())*6.*ratio*side);
            }
        }
        p.end();
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton)last_=e->position();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(e->buttons()&Qt::LeftButton) {
            auto delta=e->position()-last_;last_=e->position();
            yaw_+=delta.x()*.008;pitch_=std::clamp(pitch_+delta.y()*.008,-1.57,1.57);
            invalidate();
        }
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton){yaw_=initial_yaw;pitch_=initial_pitch;zoom_=1.;invalidate();}
    }
    void wheelEvent(QWheelEvent* e) override {
        zoom_=std::clamp(zoom_*std::exp(e->angleDelta().y()*.001),.5,4.);
        invalidate();e->accept();
    }
    void resizeEvent(QResizeEvent*) override {invalidate();}
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),palette().base());
        if(foil_.stations.empty())return;
        if(cache_.isNull())render();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(rect(),cache_);
        p.setPen(palette().text().color());
        const auto label=[&](double v){return (field_==2?locale().toString(v,'f',3):locale().toString(v,'g',5))+" "+unit_;};
        const int row=fontMetrics().height()+3;
        p.drawText(10,4,width()-20,row,Qt::AlignLeft|Qt::AlignVCenter,label_);
        p.drawText(10,4,width()-20,row,Qt::AlignRight|Qt::AlignVCenter,tr("Drag to rotate · Wheel to zoom · Double-click to reset"));
        const auto a=label(low_),b=label(high_);
        const int margin=std::max(fontMetrics().horizontalAdvance(a),fontMetrics().horizontalAdvance(b))+20;
        const QRect band(margin,height()-row/2-9,width()-2*margin,9);
        QLinearGradient colors(band.topLeft(),band.topRight());
        for(int i=0;i<=4;++i)colors.setColorAt(.25*i,viewer::scalar_field_color(high_>low_?.25*i:.5));
        p.fillRect(band,colors);
        p.drawText(10,height()-row-4,margin,row,Qt::AlignLeft|Qt::AlignVCenter,a);
        p.drawText(width()-margin-10,height()-row-4,margin,row,Qt::AlignRight|Qt::AlignVCenter,b);
    }
public:
    explicit FiniteWingView(QWidget* parent):QWidget(parent) {
        setObjectName("wingView");setFixedHeight(290);setCursor(Qt::OpenHandCursor);
    }
    void show_wing(const flow::Airfoil& foil,bool elliptical,const flow::FiniteWing& wing,flow::Air air,double speed,
                   int field,const QString& name,const std::vector<flow::WingSlice>& slices,double angle) {
        foil_=foil;span_=wing.span_m();elliptical_=elliptical;
        field_=field;label_=name;incidence_=angle*std::numbers::pi/180.;
        unit_=field_==2?"°C":field_==1?"Pa":"N/m";
        values_.clear();
        for(int i=0;i<=strips;++i) {
            const auto& slice=slices[i];
            eta_[i]=slice.eta;
            if(field_==0)values_.push_back(wing.at(.5*span_*slice.eta,air.density(),speed).lift_per_m_N);
            else for(double v:slice.tangential)
                values_.push_back(field_==1?air.dynamic_pressure(speed)*(1.-v*v):air.static_C(speed,speed*v));
        }
        auto [lo,hi]=std::minmax_element(values_.begin(),values_.end());
        low_=*lo;high_=*hi;
        if(std::max(std::abs(low_),std::abs(high_))<1.e-9)low_=high_=0.;
        invalidate();
    }
    void select(double fraction) {fraction_=fraction;invalidate();}
};

class FiniteWingDialog final:public ui::PropertiesSubWindow, private AirfoilSource {
    QComboBox *plan_,*field_;
    std::vector<flow::WingSlice> slices_;
    double peak_speed_ratio_{};
    QDoubleSpinBox *speed_,*angle_,*span_,*body_T_;
    QLabel *summary_,*probe_,*expansion_,*note_;
    QWidget* thermal_;
    QPushButton* export_;
    AirControls* air_;
    FiniteWingView* view_;
    TimeSeriesChart* chart_;
    std::optional<PanelFlow> section_;
    std::optional<flow::FiniteWing> wing_;
    FemExpansionMaterial material_{};
    bool submit() override {return export_->isEnabled();}
    double span() const {return .001*span_->value();}
    double aspect() const {return span()*span()/wing_->area_m2();}
    QString number(double x) const {return locale().toString(std::abs(x)<1.e-9?0.:x,'g',5);}
    void expand() {
        const double delta=span_->value()*material_.coefficient_per_K*(body_T_->value()-material_.reference_C);
        expansion_->setText(tr("Part material · α %1/K · Reference %2 °C · Free span change %3 mm")
            .arg(number(material_.coefficient_per_K),number(material_.reference_C),number(delta)));
    }
    void select(double mm) {
        const double fraction=std::clamp(mm/chart_->duration,0.,1.);
        const auto station=wing_->at(.5*span()*fraction,air_->state().density(),speed_->value());
        chart_->time=mm;
        chart_->load_value=station.lift_per_m_N;
        chart_->update();view_->select(fraction);
        probe_->setText(tr("From centre %1 mm    ·    Induced angle %2°")
            .arg(number(mm),number(station.induced_angle_rad*180./std::numbers::pi))
            +QStringLiteral("    ·    CL %1    ·    CDi %2").arg(number(wing_->lift_coefficient()),number(wing_->induced_drag_coefficient())));
    }
    void refresh(bool geometry=false,bool direction=false) {
        const auto air=air_->state();
        const auto speed=speed_->value();
        const bool ellipse=plan_->currentIndex()==1;
        QString error;
        if(geometry||direction) {
            wing_.reset();
            slices_.clear();
            peak_speed_ratio_=0.;
        }
        if(geometry) {
            section_.reset();
            try {section_.emplace(read_profile());}
            catch(const std::exception& e) {
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"3D profile: "<<e.what()<<std::endl;
            }
            material_=source_->currentIndex()&&live_.open_part(owner_)?
                fem_expansion_material(workspace::material_data(live_,owner_)):FemExpansionMaterial{};
            thermal_->setVisible(std::isfinite(material_.coefficient_per_K)&&material_.coefficient_per_K!=0.&&
                                 std::isfinite(material_.reference_C));
        }
        if(section_&&!wing_) {
            try {
                wing_.emplace(*section_,span(),ellipse?flow::Planform::Elliptic:flow::Planform::Rectangular,angle_->value());
                slices_=wing_->slices(*section_,FiniteWingView::strips);
                for(const auto& slice:slices_)for(double v:slice.tangential)
                    peak_speed_ratio_=std::max(peak_speed_ratio_,std::abs(v));
            }catch(const std::exception&){
                wing_.reset();
                error=tr("Cannot solve this wing. Check the profile and span.");
            }
        }
        if(!section_)error=tr("Choose one closed airfoil without holes. Align the chord with sketch X and the sharp trailing edge to the right.");
        if(wing_&&!air.low_speed(speed*std::max(1.,peak_speed_ratio_)))error=tr("Reduce the speed or angle. Limit: 100 m/s and Mach 0.3.");
        const bool ok=wing_.has_value()&&error.isEmpty();
        air_->report(speed,section_?section_->profile().chord_m:0.);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(ok);
        export_->setEnabled(ok);
        for(QWidget* plot:std::array<QWidget*,3>{view_,chart_,probe_})plot->setVisible(ok);
        note_->setVisible(ok);
        if(!thermal_->isHidden())expand();
        if(!ok){summary_->setText(error);return;}
        const auto& foil=section_->profile();
        const double force=air.dynamic_pressure(speed)*wing_->area_m2();
        summary_->setText(tr("Root chord %1 mm    ·    Area %2 m²    ·    AR %3    ·    Lift %4 N    ·    Induced drag %5 N")
            .arg(number(foil.chord_m*1000.),number(wing_->area_m2()),number(aspect()),
                 number(force*wing_->lift_coefficient()),number(force*wing_->induced_drag_coefficient())));
        note_->setText(tr("Lifting line · Straight, untwisted wing from a single profile. No stall or viscous drag.")
            +(aspect()<4.?" "+tr("Low aspect ratio. Results may be unreliable."):QString{})
            +(field_->currentIndex()?" "+tr("Section estimate at the effective angle of attack."):QString{})
            +(field_->currentIndex()==2?" "+tr("Static air temperature outside the boundary layer. This is not the skin temperature."):QString{}));
        view_->show_wing(foil,ellipse,*wing_,air,speed,field_->currentIndex(),field_->currentText(),slices_,angle_->value());
        const auto fraction=chart_->duration>0.?chart_->time/chart_->duration:.25;
        chart_->duration=.5*span_->value();
        chart_->lines={{0,tr("Lift per span"),{}}};
        chart_->load_times.clear();
        // Cosine spacing resolves the strong tip gradient.
        for(int i=0;i<=128;++i) {
            const double eta=std::sin(i*std::numbers::pi/256.);
            chart_->load_times.push_back(chart_->duration*eta);
            chart_->lines.front().y.push_back(wing_->at(.5*span()*eta,air.density(),speed).lift_per_m_N);
        }
        chart_->scale();select(fraction*chart_->duration);
    }
public:
    bool write_csv(const QString& path) const {
        if(!wing_||!export_->isEnabled())return false;
        QSaveFile file(path);
        if(!file.open(QIODevice::WriteOnly))return false;
        const auto air=air_->state();
        const auto speed=speed_->value(),force=air.dynamic_pressure(speed)*wing_->area_m2();
        QTextStream out(&file);
        out.setLocale(QLocale::c());
        out.setRealNumberPrecision(17);
        out<<"z_mm,chord_mm,lift_N_per_m,induced_angle_deg,alpha_deg,speed_m_s,T_air_C,p_abs_Pa,density_kg_m3,Mach,Re_chord,T0_C,CL,CDi,total_lift_N,induced_drag_N\n";
        for(int i=-128;i<=128;++i) {
            const double eta=std::sin(i*std::numbers::pi/256.),z=.5*span()*eta;
            const auto s=wing_->at(z,air.density(),speed);
            const auto chord=section_->profile().chord_m*(plan_->currentIndex()?std::sqrt(1.-eta*eta):1.);
            out<<z*1000.<<','<<chord*1000.<<','<<s.lift_per_m_N<<','<<s.induced_angle_rad*180./std::numbers::pi
               <<','<<angle_->value()<<','<<speed<<','<<air.temperature_K-273.15<<','<<air.pressure_Pa<<','<<air.density()
               <<','<<speed/air.sound_speed()<<','<<air.reynolds(speed,chord)<<','<<air.stagnation_C(speed)
               <<','<<wing_->lift_coefficient()<<','<<wing_->induced_drag_coefficient()
               <<','<<force*wing_->lift_coefficient()<<','<<force*wing_->induced_drag_coefficient()<<'\n';
        }
        out.flush();
        return out.status()==QTextStream::Ok&&file.commit();
    }
    FiniteWingDialog(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                     const QMap<QString,QString>& translations)
        :PropertiesSubWindow(tr("CFD – 3D wing study"),parent),AirfoilSource(this,live,selection) {
        setObjectName("finiteWingDialog");setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({940,0});set_centered_on_show();
        auto* body=content_layout();
        auto* inputs=new QGridLayout;
        const auto edit=[&](int row,int column,const QString& title,QWidget* widget) {
            auto* label=new QLabel(title,this);
            label->setBuddy(widget);
            inputs->addWidget(label,row,2*column);inputs->addWidget(widget,row,2*column+1);
            inputs->setColumnStretch(2*column+1,1);
        };
        const auto spin=[&](const char* id,double value,double low,double high,const QString& unit) {
            auto* s=new ui::DecimalDoubleSpinBox(this);
            s->setObjectName(id);s->setDecimals(2);s->setRange(low,high);s->setSuffix(unit);
            s->setValue(value);s->setKeyboardTracking(false);return s;
        };
        plan_=new QComboBox(this);
        plan_->setObjectName("wingPlan");
        plan_->addItems({tr("Rectangular wing"),tr("Elliptical wing")});
        edit(0,0,tr("Profile"),source_);edit(0,1,tr("Planform"),plan_);
        export_=new QPushButton(tr("Export span loads…"),this);
        inputs->addWidget(export_,0,4,1,2);
        speed_=spin("wingSpeed",20.,.01,100.," m/s");
        angle_=spin("wingAngle",5.,-15.,15.,"°");
        span_=spin("wingSpan",8000.,1.,200000.," mm");
        edit(1,0,tr("Air speed"),speed_);edit(1,1,tr("Angle of attack"),angle_);edit(1,2,tr("Full span"),span_);
        body->addLayout(inputs);
        air_=new AirControls(this,[this]{refresh();});body->addWidget(air_);
        const auto label=[&](const char* id) {
            auto* l=new QLabel(this);l->setObjectName(id);l->setWordWrap(true);body->addWidget(l);return l;
        };
        summary_=label("wingSummary");
        auto* options=new QHBoxLayout;
        options->addWidget(new QLabel(tr("Field"),this));
        field_=new QComboBox(this);
        field_->addItems({tr("Lift per span"),tr("Pressure difference")+" Δp",tr("Air temperature")});
        field_->setObjectName("wingField");
        options->addWidget(field_);
        probe_=new QLabel(this);probe_->setObjectName("wingProbe");probe_->setWordWrap(true);
        probe_->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        options->addWidget(probe_,1);body->addLayout(options);
        view_=new FiniteWingView(this);body->addWidget(view_);
        chart_=new TimeSeriesChart(this);chart_->setObjectName("wingChart");
        chart_->setFixedHeight(8*fontMetrics().height()+28);
        chart_->axis_label="|z| [mm]";chart_->unit="N/m";
        chart_->seek=[this](double mm){if(export_->isEnabled())select(mm);};
        body->addWidget(chart_);
        connect(field_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        thermal_=new QWidget(this);
        auto* row=new QHBoxLayout(thermal_);
        row->setContentsMargins(0,0,0,0);
        body_T_=spin("wingBodyTemperature",20.,-100.,200.," °C");
        body_T_->setToolTip(tr("Uniform material temperature for unrestrained expansion. Independent of air temperature."));
        row->addWidget(new QLabel(tr("Material temperature"),thermal_));row->addWidget(body_T_);
        expansion_=new QLabel(thermal_);expansion_->setObjectName("wingExpansion");expansion_->setWordWrap(true);
        row->addWidget(expansion_,1);body->addWidget(thermal_);
        note_=label("wingNote");
        connect(body_T_,&QDoubleSpinBox::valueChanged,this,[this]{expand();});
        connect(source_,&QComboBox::currentIndexChanged,this,[this]{refresh(true);});
        connect(plan_,&QComboBox::currentIndexChanged,this,[this]{refresh(false,true);});
        connect(angle_,&QDoubleSpinBox::valueChanged,this,[this]{refresh(false,true);});
        connect(span_,&QDoubleSpinBox::valueChanged,this,[this]{refresh(false,true);});
        connect(speed_,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});
        connect(export_,&QPushButton::clicked,this,[this,translations] {
            const auto working=parentWidget()->property("instanceWorkingDirectory").toString();
            const auto path=save_file(this,tr("Export span loads…"),QDir(working).filePath("Wing.csv"),tr("Span loads (*.csv)"),"csv",translations);
            if(!path.isEmpty()&&!write_csv(path))show_submission_error(tr("Cannot save span loads."));
        });
        refresh(true);
    }
};
