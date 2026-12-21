class TunnelView final:public FlowSolidView {
    const kernel::ViewerMesh* mesh_{};
    flow::TunnelBox box_;
    double mm_{};
    bool dark() const {return palette().base().color().lightness()<128;}
    QColor inlet() const {return dark()?QColor(44,218,248):QColor(0,105,141);}
    QColor outlet() const {return dark()?QColor(255,177,76):QColor(167,75,0);}
    void changeEvent(QEvent* e) override {
        if(e->type()==QEvent::PaletteChange)invalidate();
        FlowSolidView::changeEvent(e);
    }
    void render() {
        const double ratio=std::max(2.,devicePixelRatioF());
        cache_=QImage(size()*ratio,QImage::Format_ARGB32_Premultiplied);
        const int w=cache_.width(),h=cache_.height();
        const Camera camera{std::sin(yaw_),std::cos(yaw_),std::sin(pitch_),std::cos(pitch_)};
        const auto project=[&](kernel::Vec3 p){return camera(p.x,p.y,p.z);};
        const auto l=box_.low,r=box_.high;
        const auto position=[&](double u,double v,double t) {
            return project(box_.world({std::lerp(l.x,r.x,u),std::lerp(l.y,r.y,v),std::lerp(l.z,r.z,t)}));
        };
        const auto mid=position(.5,.5,.5);
        double dx=0.,dy=0.;
        for(double u:{-.16,1.})for(double v:{0.,1.})for(double t:{0.,1.}) {
            const auto pt=position(u,v,t);
            dx=std::max(dx,std::abs(pt.x-mid.x));dy=std::max(dy,std::abs(pt.y-mid.y));
        }
        const double scale=zoom_*std::min(.47*w/dx,.415*h/dy);
        const auto screen=[&](Point p) {
            return Point{w*.5+(p.x-mid.x)*scale,h*.52+(p.y-mid.y)*scale,(p.depth-mid.depth)*scale};
        };
        const auto at=[&](double u,double v,double t){
            const auto p=screen(position(u,v,t));return QPointF(p.x,p.y);
        };
        {
            QPainter p(&cache_);
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient bg(0,0,0,h);
            bg.setColorAt(0,dark()?QColor(29,46,65):QColor(245,250,255));
            bg.setColorAt(1,dark()?QColor(12,21,32):QColor(213,228,240));
            p.fillRect(cache_.rect(),bg);
            p.setPen(QPen(dark()?QColor(144,184,212,120):QColor(51,99,131,150),ratio));
            p.setBrush(QColor(119,188,234,17));
            for(double v:{0.,1.})p.drawPolygon(QPolygonF{at(0,v,0),at(1,v,0),at(1,v,1),at(0,v,1)});
            p.setPen(QPen(dark()?QColor(144,184,212,46):QColor(35,91,125,48),ratio*.65));
            for(int i=1;i<10;++i) {
                p.drawLine(at(0,0,.1*i),at(1,0,.1*i));
                p.drawLine(at(.1*i,0,0),at(.1*i,0,1));
            }
            for(double u:{0.,1.}) {
                auto color=u?outlet():inlet();
                p.setPen(QPen(color,1.4*ratio));
                color.setAlpha(38);p.setBrush(color);
                p.drawPolygon(QPolygonF{at(u,0,0),at(u,1,0),at(u,1,1),at(u,0,1)});
            }
            p.setPen(QPen(inlet(),2.*ratio,Qt::SolidLine,Qt::RoundCap));
            for(double t:{.125,.375,.625,.875}) {
                const auto tip=at(.065,.5,t),start=at(-.15,.5,t);
                const auto diff=tip-start;
                const double len=std::hypot(diff.x(),diff.y());
                if(len<5.*ratio) {p.drawEllipse(tip,3.*ratio,3.*ratio);continue;}
                const auto back=diff*std::min(.35,9.*ratio/len);
                p.drawLine(start,tip);
                for(double s:{-.5,.5})p.drawLine(tip,tip-back+QPointF(back.y(),-back.x())*s);
            }
        }
        Surface surface(cache_,false);
        if(!dark())surface.plain=QColor(89,121,147);
        std::vector<Point> pts;
        pts.reserve(mesh_->vertices.size());
        for(const auto& v:mesh_->vertices)pts.push_back(screen(camera(mm_*v.x,mm_*v.y,mm_*v.z)));
        const auto& ids=mesh_->triangles;
        for(std::size_t i=0;i+2<ids.size();i+=3)
            surface.triangle(pts.at(ids[i]),pts.at(ids[i+1]),pts.at(ids[i+2]));
        QPainter p(&cache_);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF origin(48.*ratio,h-48.*ratio);
        const auto axis=[&](Point v,QColor c,const char* label) {
            const QPointF dir(v.x,v.y);
            p.setPen(QPen(dark()?c:c.darker(188),2.*ratio));p.drawLine(origin,origin+dir*27.*ratio);
            auto font=p.font();font.setPixelSize(int(12*ratio));p.setFont(font);
            const auto end=origin+dir*38.*ratio;
            p.drawText(QRectF(end.x()-8*ratio,end.y()-8*ratio,16.*ratio,16.*ratio),Qt::AlignCenter,QString::fromLatin1(label));
        };
        axis(camera(1,0,0),QColor(255,123,110),"X");
        axis(camera(0,1,0),QColor(128,228,162),"Y");
        axis(camera(0,0,1),QColor(98,173,255),"Z");
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        if(!mesh_){p.fillRect(rect(),palette().base());return;}
        if(cache_.isNull())render();
        p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(rect(),cache_);
        int x=13;
        for(auto pair:{std::pair{inlet(),tr("Inlet")},std::pair{outlet(),tr("Outlet")}}) {
            p.setPen(pair.first);
            p.drawText(x,6,width()-x,fontMetrics().height(),Qt::AlignLeft,QStringLiteral("●  ")+pair.second);
            x+=fontMetrics().horizontalAdvance(pair.second)+42;
        }
        p.setPen(dark()?QColor(192,211,228):QColor(46,70,89));
        p.drawText(x,6,width()-x-12,fontMetrics().height(),Qt::AlignRight,
                   tr("Drag to rotate · Wheel to zoom · Double-click to reset"));
    }
public:
    explicit TunnelView(QWidget* parent):FlowSolidView(parent,-.51,.49) {
        setObjectName("tunnelView");setMinimumHeight(355);setCursor(Qt::OpenHandCursor);
    }
    void display(const kernel::ViewerMesh& mesh,double mm,const flow::TunnelBox& box) {
        if(mesh_==&mesh&&mm==mm_&&box.low==box_.low&&box.high==box_.high&&
           box.x==box_.x&&box.y==box_.y&&box.z==box_.z)return;
        mesh_=&mesh;mm_=mm;box_=box;invalidate();
    }
};

struct TunnelSource {
    assembly::FemSourceSelection key;
    kernel::BodySnapshot solid;
};
struct PreparedTunnel {
    TunnelSource source;
    double mm;
    flow::TunnelSettings settings;
    flow::TunnelDomain domain;
    bool matches(const TunnelSource& other,double scale,const flow::TunnelSettings& request) const {
        if(mm!=scale||settings!=request||source.key!=other.key)return false;
        if(source.solid.shares_with(other.solid))return true;
        // Assembly publication can wrap the same immutable shape in a new placement packet.
        const auto& a=source.solid.get();
        const auto& b=other.solid.get();
        return a.kernel_shape!=kernel::kernel_body_compound&&a.kernel_shape==b.kernel_shape&&
               a.kernel_placements==b.kernel_placements;
    }
};

// A study belongs to this open document only. Never serialize or edit CAD history.
struct TunnelSession:QObject {
    explicit TunnelSession(QWidget* owner):QObject(owner){}
    std::weak_ptr<const int> document;
    AirfoilLoadSettings air;
    std::optional<PreparedTunnel> accepted;
    static TunnelSession* for_document(QWidget* parent,const std::shared_ptr<const int>& key) {
        for(auto* obj:parent->children())if(auto* session=dynamic_cast<TunnelSession*>(obj)) {
            if(session->document.expired())session->deleteLater();
            else if(session->document.lock()==key)return session;
        }
        auto* session=new TunnelSession(parent);
        session->document=key;
        return session;
    }
};

class WindTunnelDialog final:public ui::PropertiesSubWindow {
    const workspace::Workspace& live_;
    std::string id_;
    std::uint64_t revision_{};
    double mm_=1.;
    TunnelSession* session_{};
    std::vector<TunnelSource> sources_;
    QComboBox* source_;
    QDoubleSpinBox *speed_,*azimuth_,*elevation_,*inlet_,*outlet_,*side_,*vertical_;
    QCheckBox* reverse_;
    QPushButton* export_;
    AirControls* air_;
    TunnelView* view_;
    QLabel* report_;
    bool ready_{};
    std::optional<PreparedTunnel> draft_;

    void collect(QWidget* parent,const std::string& selection,const std::string& selected_path) {
        int preferred=-1,saved=-1;
        QMap<QString,int> labels;
        const auto add=[&](assembly::FemSourceSelection key,const std::string& label,const kernel::BodySnapshot& solid) {
            const auto& body=solid.get();
            if(!body.has_solid()||body.kernel_shape.empty()||body.invalid_imported_geometry||
               !body.calculation_errors.empty()||body.mesh.vertices.empty()||body.mesh.triangles.empty())return;
            QString name=QString::fromStdString(label.empty()?key.body_id:label);
            const auto count=++labels[name];
            if(count>1)name+=QStringLiteral("  [%1]").arg(count);
            const int row=source_->count();
            source_->addItem(name,QString::fromStdString(key.instance_path));
            const bool match=key.instance_path.empty()?selection==key.body_id:
                selected_path==key.instance_path||(!selection.empty()&&selected_path.empty()&&
                    assembly::InstancePath{}.child(selection).encoded()==key.instance_path);
            if(match&&(preferred<0||selection==key.body_id))preferred=row;
            if(session_->accepted&&session_->accepted->source.key==key)saved=row;
            sources_.push_back({std::move(key),solid});
        };
        const auto init=[&](const auto* state) {
            revision_=state->session.revision();
            mm_=document::length_unit_mm(state->session.document().document_units.at("Length"));
            session_=TunnelSession::for_document(parent,state->runtime_identity);
        };
        if(const auto* part=live_.open_part(id_)) {
            init(part);
            const auto& graph=part->session.document().body_history;
            const auto& history=part->session.calculated_boundaries();
            if(history.empty()||!history.back().calculation_errors.empty())return;
            for(const auto& key:history.back().kernel_compound_bodies) {
                const auto* solid=workspace::calculated_material_source(part->session,key);
                if(!solid)continue;
                const auto* body=graph.find(key);
                add({{},id_,key},body?body->name:graph.find_boolean(key)->name,*solid);
            }
        } else if(const auto* assembly=live_.open_assembly(id_)) {
            init(assembly);
            for(const auto& item:workspace::assembly_fem_published_bodies(live_,id_)) {
                const auto path=assembly::InstancePath::decode(item.source.instance_path);
                const auto* top=assembly->session.document().find_occurrence(path.occurrence_ids.front());
                std::string name=item.occurrence_name;
                if(top&&!top->name.empty()&&top->name!=name)name=top->name+" / "+name;
                add(item.source,name+" / "+(item.body_name.empty()?item.source.body_id:item.body_name),item.geometry);
            }
        }
        if(preferred>=0||saved>=0)source_->setCurrentIndex(preferred>=0?preferred:saved);
    }
    bool current() const {
        if(!session_||live_.active_document_id()!=id_)return false;
        const auto same=[&](const auto* state) {
            return state&&session_->document.lock()==state->runtime_identity&&state->session.revision()==revision_;
        };
        return same(live_.open_part(id_))||same(live_.open_assembly(id_));
    }
    flow::TunnelSettings inputs() const {
        return {azimuth_->value(),elevation_->value(),reverse_->isChecked(),inlet_->value(),outlet_->value(),
                side_->value(),vertical_->value()};
    }
    const TunnelSource& selected() const {return sources_.at(source_->currentIndex());}
    const PreparedTunnel* result() const {
        if(source_->currentIndex()<0)return nullptr;
        const auto request=inputs();
        for(const auto* saved:std::array<const std::optional<PreparedTunnel>*,2>{&draft_,&session_->accepted})
            if(*saved&&(*saved)->matches(selected(),mm_,request))return &**saved;
        return nullptr;
    }
    void refresh() {
        if(!ready_)return;
        show_submission_error({});
        air_->report(speed_->value(),std::nullopt);
        const auto ok=source_->currentIndex()>=0&&current();
        export_->setEnabled(ok);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(ok);
        view_->setVisible(ok);
        if(!ok) {
            report_->setText(tr("Open a calculated solid or regenerate the model and reopen the tunnel."));
            return;
        }
        const auto& mesh=selected().solid.get().mesh;
        const auto* prepared=result();
        const auto box=prepared?prepared->domain.box:flow::preview_tunnel(mesh.vertices,mm_,inputs());
        view_->display(mesh,mm_,box);
        const auto size=QStringLiteral("%1 × %2 × %3 mm")
            .arg(locale().toString(box.high.x-box.low.x,'f',2),locale().toString(box.high.z-box.low.z,'f',2),
                 locale().toString(box.high.y-box.low.y,'f',2));
        report_->setText(prepared?tr("Length × width × height   %1    ·    Air volume   %2 m³")
            .arg(size,locale().toString(prepared->domain.air_mm3*1.e-9,'g',8)):
            tr("Preview   ·   Length × width × height   ≈ %1").arg(size));
    }
    bool prepare() {
        if(source_->currentIndex()<0||!current()) {refresh();return false;}
        if(result())return true;
        const auto request=inputs();
        const auto source=selected();
        try {
            auto domain=ui::run_background_task([body=source.solid,mm=mm_,request] {
                return flow::calculate_tunnel(body.get(),mm,request);
            });
            draft_=PreparedTunnel{source,mm_,request,std::move(domain)};
            refresh();
            return current()&&result();
        } catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"Tunnel: "<<e.what()<<std::endl;
            show_submission_error(tr("Cannot create one connected air volume. Check the solid, closed cavities and clearances."));
            return false;
        }
    }
    bool submit() override {
        if(!prepare())return false;
        const auto* calculated=result();
        if(draft_&&calculated==&*draft_)session_->accepted=std::move(draft_);
        session_->air.speed=speed_->value();
        air_->store(session_->air);
        return true;
    }
public:
    const flow::TunnelDomain* domain() const {
        const auto* calculated=result();
        return calculated?&calculated->domain:nullptr;
    }
    bool write_step(const QString& path) {
        if(!prepare())return false;
        try {
            const auto bytes=ui::run_background_task([data=*domain()]{return flow::tunnel_step(data);});
            if(current()) {
                QSaveFile file(path);
                const auto size=qint64(bytes.size());
                if(file.open(QIODevice::WriteOnly)&&file.write(bytes.data(),size)==size&&file.commit())return true;
            }
        } catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"Tunnel STEP: "<<e.what()<<std::endl;
        }
        show_submission_error(tr("Cannot save the air volume."));
        return false;
    }
    WindTunnelDialog(QWidget* parent,const workspace::Workspace& live,const QString& selection,
                     const QString& path,const QMap<QString,QString>& translations)
        :PropertiesSubWindow(tr("CFD – Wind tunnel"),parent),live_(live),id_(live.active_document_id()) {
        setObjectName("windTunnelDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({976,0});set_centered_on_show();
        auto* layout=content_layout();
        auto* grid=new QGridLayout;
        layout->addLayout(grid);
        const auto field=[&](int row,int col,const QString& title,QWidget* control,int columns=1) {
            auto* label=new QLabel(title,this);label->setBuddy(control);
            grid->addWidget(label,row,col*2);grid->addWidget(control,row,col*2+1,1,columns);
            grid->setColumnStretch(col*2+1,1);
        };
        source_=new QComboBox(this);
        source_->setObjectName("tunnelSource");
        source_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        field(0,0,tr("Solid body"),source_,3);
        try {collect(parent,selection.toStdString(),path.toStdString());}catch(const std::exception&){sources_.clear();source_->clear();}
        const auto* saved=session_&&session_->accepted?&*session_->accepted:nullptr;
        const auto initial=saved?saved->settings:flow::TunnelSettings{};
        const auto spin=[&](const char* id,double value,double low,double high,const QString& unit) {
            auto* s=new ui::DecimalDoubleSpinBox(this);
            s->setObjectName(id);s->setDecimals(2);s->setRange(low,high);s->setSuffix(unit);
            s->setValue(value);s->setKeyboardTracking(false);
            connect(s,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});return s;
        };
        speed_=spin("tunnelSpeed",saved?session_->air.speed:20.,.01,100.," m/s");
        field(0,2,tr("Air speed"),speed_);
        export_=new QPushButton(tr("Export air volume…"),this);
        grid->addWidget(export_,0,6,1,2);
        azimuth_=spin("tunnelAzimuth",initial.azimuth_deg,-180.,180.,"°");
        elevation_=spin("tunnelElevation",initial.elevation_deg,-90.,90.,"°");
        field(1,0,tr("Direction in XY"),azimuth_);
        field(1,1,tr("Tilt towards +Z"),elevation_);
        reverse_=new QCheckBox(tr("Reverse direction"),this);
        reverse_->setObjectName("tunnelReverse");reverse_->setChecked(initial.reverse);
        grid->addWidget(reverse_,1,4,1,4);
        const auto gap=[&](const char* id,double value) {return spin(id,value,.01,1.e7," mm");};
        inlet_=gap("tunnelInlet",initial.inlet_mm);outlet_=gap("tunnelOutlet",initial.outlet_mm);
        side_=gap("tunnelSide",initial.side_mm);vertical_=gap("tunnelVertical",initial.vertical_mm);
        field(2,0,tr("Upstream"),inlet_);field(2,1,tr("Downstream"),outlet_);
        field(2,2,tr("Each side"),side_);field(2,3,tr("Above and below"),vertical_);
        air_=new AirControls(this,[this]{refresh();});layout->addWidget(air_);
        if(saved)air_->restore(session_->air);
        report_=new QLabel(this);report_->setObjectName("tunnelDimensions");report_->setWordWrap(true);
        view_=new TunnelView(this);layout->addWidget(view_,1);
        layout->addWidget(report_);
        auto* note=new QLabel(tr("OK prepares the air volume for this session. Arrows show the inlet direction. STEP contains geometry only."),this);
        note->setWordWrap(true);layout->addWidget(note);
        connect(source_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        connect(reverse_,&QCheckBox::toggled,this,[this]{refresh();});
        connect(export_,&QPushButton::clicked,this,[this,translations] {
            const auto working=parentWidget()->property("instanceWorkingDirectory").toString();
            const auto path=save_file(this,tr("Export air volume…"),QDir(working).filePath("Tunnel.step"),
                                      tr("STEP (*.step)"),"step",translations);
            if(!path.isEmpty())write_step(path);
        });
        ready_=true;
        refresh();
    }
};
