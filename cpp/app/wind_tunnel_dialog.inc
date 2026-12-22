// Transient CAD wires have no pick identities and never enter the document.
// Draw both end outlines and world-space flow arrows.
void display_tunnel_wire(viewer::MeshView& view,const flow::TunnelBox& box,double mm,int covered,bool frame) {
    std::vector<kernel::ViewerEdge> edges;
    std::vector<kernel::Vec3> bounds;
    const auto lo=box.low,hi=box.high;
    const auto point=[&](double u,double v,double w) {
        const auto p=box.world({std::lerp(lo.x,hi.x,u),std::lerp(lo.y,hi.y,.5+.5*v),std::lerp(lo.z,hi.z,.5+.5*w)});
        return kernel::Vec3{p.x/mm,p.y/mm,p.z/mm};
    };
    const auto line=[&](const char* color,std::vector<kernel::Vec3> points) {
        auto& e=edges.emplace_back();e.overlay=true;e.color=color;e.points=std::move(points);
    };
    const bool dark=view.palette().base().color().lightness()<128;
    const char* inlet=dark?"#19DDF5":"#0086AF";
    const char* outlet=dark?"#FFB14B":"#DB6D08";
    const char* wall=dark?"#779DAE":"#608497";
    for(int side:{0,1}) {
        std::vector<kernel::Vec3> rim;
        if(box.circular) {
            for(int i=0;i<=96;++i) {
                const double angle=2.*std::numbers::pi*i/96.;
                rim.push_back(point(side,std::cos(angle),std::sin(angle)));
                if(!side&&i<96&&i%12==0)line(wall,{rim.back(),point(1.,std::cos(angle),std::sin(angle))});
            }
        } else {
            for(int i:{0,1,3,2,0})rim.push_back(point(side,(i&1)?1.:-1.,(i&2)?1.:-1.));
            if(!side)for(double y:{-1.,1.})for(double z:{-1.,1.})line(wall,{point(0,y,z),point(1,y,z)});
        }
        bounds.insert(bounds.end(),rim.begin(),rim.end());
        line(side?outlet:inlet,std::move(rim));
    }
    const double length=hi.x-lo.x;
    const double shaft=std::min(.15*length,.28*std::min(hi.y-lo.y,hi.z-lo.z));
    for(double v:{-.6,0.,.6})for(double w:{-.6,0.,.6}) {
        if(box.circular&&v*w!=0.)continue;
        const double tip=.5*shaft/length,base=tip-.32*shaft/length;
        line(inlet,{point(-tip,v,w),point(tip,v,w)});
        for(double sign:{-1.,1.}) {
            line(inlet,{point(base,v+sign*.25*shaft/(hi.y-lo.y),w),point(tip,v,w),
                        point(base,v,w+sign*.25*shaft/(hi.z-lo.z))});
        }
    }
    view.set_transient_edges(std::move(edges));
    if(frame) {
        view.fit_points(bounds,true);
        const int offset=std::clamp(covered,0,view.width()/2);
        auto pose=view.camera_state();
        const auto axis=[](kernel::Vec3 p){return QVector3D(float(p.x),float(p.y),float(p.z));};
        const auto local=QQuaternion::fromAxes(axis(box.x),axis(box.y),axis(box.z)).conjugated();
        const auto r=QQuaternion::fromAxisAndAngle(1,0,0,27.f)*QQuaternion::fromAxisAndAngle(0,1,0,-36.f)*local;
        pose[0]=r.scalar();pose[1]=r.x();pose[2]=r.y();pose[3]=r.z();
        pose[4]*=std::min(view.width(),view.height())/double(std::max(1,std::min(view.width()-offset,view.height())));
        pose[5]-=.5f*offset;
        view.set_camera_state(pose);
    }
}

struct TunnelSource {
    assembly::FemSourceSelection key;
    kernel::BodySnapshot solid;
};
struct PreparedTunnel {
    TunnelSource source;
    double mm;
    flow::TunnelSettings settings;
    flow::TunnelDomain domain;
    std::shared_ptr<const TunnelSolution> solution;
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
    TunnelDisplay display;
    std::weak_ptr<const TunnelSolution> displayed;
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

class WindTunnelDialog final:public AirSourcePlacement {
    const bool external_;
    QTabWidget* pages_{};
    void frame_changed()override{refresh();}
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
    viewer::MeshView& view_;
    std::array<float,11> previous_camera_;
    std::vector<kernel::ViewerEdge> previous_edges_;
    std::optional<flow::TunnelBox> preview_;
    std::map<viewer::ReferenceVisibility,bool> visibility_;
    QComboBox* profile_;
    QDoubleSpinBox* length_;
    bool valid_profile_{true};
    QLabel* report_;
#ifdef ZIMA_ENABLE_FEM_MESHER
    QDoubleSpinBox *near_,*far_,*across_;
    QComboBox* display_;
    QPushButton *solve_,*vtu_;
    QLabel* balance_;
    QCheckBox *wake_,*paths_;
    QSpinBox* seeds_;
    QDoubleSpinBox *area_,*chord_;
    QLabel* note_;
    bool running_{};
    std::atomic_bool stop_{};
#endif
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
            source_->setItemData(row,QString::fromStdString(key.body_id),Qt::UserRole+1);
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
            const auto& doc=state->session.document();
            if(external_)return;
            for(const auto& sk:doc.sketches) {
                if(!usable(doc,sk))continue;
                if constexpr(requires {doc.body_history;}) {
                    const auto* container=doc.find_container(sk.owner_container_id);
                    if(container&&container->feature_kind!=document::FeatureKind::Sketch)continue;
                }
                profile_->addItem(QString::fromStdString(sk.name),QString::fromStdString(sk.id));
                if(selection==sk.id||(!selection.empty()&&selection==sk.owner_container_id))profile_->setCurrentIndex(profile_->count()-1);
            }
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
    std::optional<flow::TunnelInlet> inlet_profile_;
    void resolve_profile() {
        inlet_profile_.reset();
        const bool automatic=profile_->currentIndex()==0;
        valid_profile_=automatic;
        for(auto* s:{azimuth_,elevation_,inlet_,outlet_,side_,vertical_})s->setEnabled(automatic);
        length_->setEnabled(!automatic);
        if(automatic||!current())return;
        const auto id=profile_->currentData().toString().toStdString();
        const auto read=[&](const auto& doc) {
            const auto it=std::ranges::find(doc.sketches,id,&sketcher::Sketch::id);
            if(it==doc.sketches.end()||!usable(doc,*it))return;
            document::Placement placement;
            if constexpr(requires {doc.body_history;}) {
                const auto* owner=doc.body_owner_for_object(it->id);
                if(!owner)return;
                placement=owner->scope.placement;
            }
            inlet_profile_=flow::tunnel_inlet(document::cam_sketch_request(*it,placement,{},true),mm_);
            valid_profile_=true;
        };
        try {
            if(const auto* part=live_.open_part(id_))read(part->session.document());
            else if(const auto* assembly=live_.open_assembly(id_))read(assembly->session.document());
        } catch(const std::exception&) {valid_profile_=false;}
    }
    flow::TunnelSettings inputs() const {
        flow::TunnelSettings s;
        s.reverse=reverse_->isChecked();
        if(inlet_profile_&&!external_) {
            s.inlet=inlet_profile_;
            s.length_mm=length_->value();
        } else {
            s.azimuth_deg=azimuth_->value();s.elevation_deg=elevation_->value();
            if(external_) {
                const auto f=kernel::annotation_frame({},{frame_.rotation_x,frame_.rotation_y,frame_.rotation_z});
                s.orientation=std::array<kernel::Vec3,2>{f.axes[2],f.axes[1]};
                s.azimuth_deg=s.elevation_deg=0.;
            }
            s.inlet_mm=inlet_->value();s.outlet_mm=outlet_->value();
            s.side_mm=side_->value();s.vertical_mm=vertical_->value();
        }
        return s;
    }
    const TunnelSource& selected() const {return sources_.at(source_->currentIndex());}
    const PreparedTunnel* result() const {
        if(!frame_valid_||!valid_profile_||source_->currentIndex()<0)return nullptr;
        const auto request=inputs();
        for(const auto* saved:std::array<const std::optional<PreparedTunnel>*,2>{&draft_,&session_->accepted})
            if(*saved&&(*saved)->matches(selected(),mm_,request))return &**saved;
        return nullptr;
    }
#ifdef ZIMA_ENABLE_FEM_MESHER
    void refresh_solution(bool ok) {
        const auto data=ok?solution():nullptr;
        note_->setText(external_?tr("Inviscid estimate. No lift, total drag, turbulence or separation prediction. Check mesh and domain sensitivity."):wake_->isChecked()
            ?tr("Straight wing only. Prescribed wake and lifting-line estimate without viscosity, stall or drag. Session only.")
            :tr("Steady incompressible potential flow without circulation or viscosity. No lift or drag prediction. Session only."));
        vtu_->setEnabled(bool(data));
        solve_->setEnabled(ok&&!data);
        display_->setEnabled(ok);
        const auto field=AirDisplay(display_->currentIndex());
        across_->setEnabled(ok&&field!=AirDisplay::None&&field!=AirDisplay::Surface&&field!=AirDisplay::StreamSpeed);
        paths_->setVisible(external_&&field==AirDisplay::Surface);
        paths_->setEnabled(ok);
        seeds_->setEnabled(ok&&(field==AirDisplay::StreamSpeed||(field==AirDisplay::Surface&&paths_->isChecked())));
        if(!data) {
            balance_->setText(tr("Solve to display results in the 3D view after OK."));
            return;
        }
        const auto& f=data->field;
        const double speed=speed_->value();
        QString text=tr("%1 cells   ·   %2 iterations   ·   residual %3   ·   in / out %4 / %5 m³/s")
            .arg(locale().toString(qulonglong(data->mesh.cells.size())),locale().toString(f.iterations),
                 locale().toString(f.residual,'g',3),locale().toString(speed*f.inlet_m2,'g',8),
                 locale().toString(speed*f.outlet_m2,'g',8));
        if(speed*data->peak>=.3*air_->state().sound_speed())
            text+="   "+tr("Local Mach ≥ 0.3. Check compressibility.");
        if(external_) {
            const auto loads=flow::pressure_load(data->mesh,f,speed,air_->state().density(),
                {frame_.x*mm_,frame_.y*mm_,frame_.z*mm_});
            const auto triple=[this](kernel::Vec3 p,double factor=1.) {
                return QStringLiteral("(%1, %2, %3)").arg(locale().toString(p.x*factor,'g',5),
                    locale().toString(p.y*factor,'g',5),locale().toString(p.z*factor,'g',5));
            };
            const auto q=.5*air_->state().density()*speed*speed;
            text+="\n"+tr("Pressure only · XYZ   F %1 N   M %2 N·m")
                .arg(triple(loads.force_n),triple(loads.moment_nm));
            if(area_->value()>0.&&chord_->value()>0.)
                text+="\n"+QStringLiteral("Cᶠ %1    Cᵐ %2").arg(triple(loads.force_n,1./(q*area_->value())),
                    triple(loads.moment_nm,1./(q*area_->value()*chord_->value())));
        }
        if(f.lift) {
            const double scale=.5*air_->state().density()*speed*speed*f.lift->area_m2;
            text+="\n"+tr("Lift from circulation %1 N  ·  CL %2  ·  Surface pressure integral %3 N")
                .arg(locale().toString(scale*f.lift->circulation_cl,'f',2),locale().toString(f.lift->circulation_cl,'f',4),
                     locale().toString(scale*f.lift->pressure_cl,'f',2));
        }
        balance_->setText(text);
    }
    void solve_flow() {
        if(running_){stop_=true;return;}
        if(!prepare()||solution())return;
        const auto fine=near_->value(),coarse=far_->value();
        if(fine>coarse) {
            show_submission_error(tr("The near-body size must not exceed the outer size."));
            return;
        }
        auto data=*result();
        const bool lifting=wake_->isChecked();
        struct InvalidWing:std::runtime_error {using std::runtime_error::runtime_error;};
        running_=true;stop_=false;
        solve_->setText(tr("Stop"));
        balance_->setText(tr("Generating the air mesh…"));
        QString error;
        try {
            FemTaskProgress progress([this](const FemProgress& p){
                if(p.phase==FemProgressPhase::SolvingSystem)
                    balance_->setText(tr("Solving 3D flow · iteration %1").arg(qulonglong(p.completed)));
            });
            data.solution=ui::run_background_task([domain=data.domain,settings=data.settings,fine,coarse,
                                                  lifting,source=data.source.solid,mm=data.mm,
                                                  report=progress.callback(),stop=&stop_] {
                const auto check=[&](const FemProgress& p) {
                    if(stop->load())throw std::runtime_error("Cancelled");
                    report(p);
                };
                std::optional<flow::WingWake> wake;
                if(lifting) {
                    try {wake=flow::wing_wake(source.get(),mm,settings);}
                    catch(const std::invalid_argument& e) {throw InvalidWing(e.what());}
                }
                auto r=std::make_shared<TunnelSolution>();
                r->near_mm=fine;r->far_mm=coarse;
                r->mesh=mesh_tunnel(domain,settings,fine,coarse,check);
                check({FemProgressPhase::SolvingSystem});
                r->field=flow::solve_air(r->mesh,domain.box,[&](unsigned i,double){
                    check({FemProgressPhase::SolvingSystem,i});
                },wake?&*wake:nullptr);
                const auto ratio=r->field.material_mm3/domain.material_mm3;
                if(r->field.skin.empty()||!std::isfinite(ratio)||std::abs(ratio-1.)>.08)
                    throw std::domain_error("Insufficient body resolution");
                for(auto v:r->field.velocity)r->peak=std::max(r->peak,std::hypot(v.x,v.y,v.z));
                return r;
            },nullptr,solve_);
            if(current()&&!stop_&&data.matches(selected(),mm_,inputs()))draft_=std::move(data);
        } catch(const InvalidWing&) {
            error=tr("Use a straight, constant-section wing with chord along +X, span along Z, aspect ratio ≥ 2, no tilt or reversal and incidence within ±15°.");
        } catch(const std::length_error&) {
            error=tr("Too many air cells. Increase the mesh sizes or shorten the tunnel.");
        } catch(const std::domain_error&) {
            error=tr("The air mesh does not resolve the solid. Reduce the near-body size.");
        } catch(const std::exception& e) {
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_AIRFOIL"))std::cerr<<"3D flow: "<<e.what()<<std::endl;
            error=tr("Air mesh or 3D solve failed. Check the body and mesh sizes.");
        }
        running_=false;
        solve_->setText(tr("Solve 3D flow"));
        refresh();
        if(!stop_&&!error.isEmpty())show_submission_error(error);
    }
#endif
    void refresh() {
        if(!ready_)return;
        show_submission_error({});
        air_->report(speed_->value(),std::nullopt);
        const auto ok=frame_valid_&&valid_profile_&&source_->currentIndex()>=0&&current();
        export_->setEnabled(ok);
#ifdef ZIMA_ENABLE_FEM_MESHER
        refresh_solution(ok);
#endif
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(ok);
        if(!ok) {
            if(current()){view_.set_transient_edges({});preview_.reset();}
            report_->setText(!frame_valid_?tr("Repair the air source placement."):!valid_profile_?tr("Select one closed rectangle or circle for the tunnel inlet."):tr("Open a calculated solid or regenerate the model and reopen the tunnel."));
            return;
        }
        const auto& mesh=selected().solid.get().mesh;
        const auto* prepared=result();
        const auto box=prepared?prepared->domain.box:flow::preview_tunnel(mesh.vertices,mm_,inputs());
        if(!preview_||box.low!=preview_->low||box.high!=preview_->high||box.x!=preview_->x||
           box.y!=preview_->y||box.circular!=preview_->circular) {
            const bool first=!preview_;
            const auto pose=view_.camera_state();
            preview_=box;
            display_tunnel_wire(view_,box,mm_,isVisible()?width():510,true);
            if(!first) {
                auto updated=view_.camera_state();
                std::copy_n(pose.begin(),4,updated.begin());
                view_.set_camera_state(updated);
            }
        }
        const auto size=QStringLiteral("%1 × %2 × %3 mm")
            .arg(locale().toString(box.high.x-box.low.x,'f',2),locale().toString(box.high.z-box.low.z,'f',2),
                 locale().toString(box.high.y-box.low.y,'f',2));
        report_->setText(prepared?tr("Length × width × height   %1    ·    Air volume   %2 m³")
            .arg(size,locale().toString(prepared->domain.air_mm3*1.e-9,'g',8)):
            tr("Preview   ·   Length × width × height   ≈ %1").arg(size));
    }
    bool prepare() {
        if(!frame_valid_||!valid_profile_||source_->currentIndex()<0||!current()) {refresh();return false;}
        if(result())return true;
        const auto request=inputs();
        const auto source=selected();
        try {
            auto domain=ui::run_background_task([body=source.solid,mm=mm_,request] {
                return flow::calculate_tunnel(body.get(),mm,request);
            });
            draft_=PreparedTunnel{source,mm_,request,std::move(domain),{}};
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
#ifdef ZIMA_ENABLE_FEM_MESHER
        const bool valid_solution=bool(solution());
#endif
        if(draft_&&calculated==&*draft_)session_->accepted=std::move(draft_);
#ifdef ZIMA_ENABLE_FEM_MESHER
        if(!valid_solution)session_->accepted->solution.reset();
        session_->display={AirDisplay(display_->currentIndex()),across_->value(),external_&&paths_->isChecked(),unsigned(seeds_->value())};
        setProperty("publishFlow",bool(session_->accepted->solution)&&session_->display.field!=AirDisplay::None);
#endif
        session_->air.speed=speed_->value();
        air_->store(session_->air);
        return true;
    }
public:
    void publish(viewer::MeshView& view) const {
        if(!current()||!session_->accepted)return;
        const auto& data=*session_->accepted;
        if(!property("publishFlow").toBool()) {
            if(!view.property("tunnelDisplayMode").isValid())view.setProperty("tunnelDisplayMode",int(view.display_mode()));
            session_->displayed.reset();
            view.set_analysis_mesh_edges(false);
            view.set_result_caption({});
            view.set_display_mode(static_cast<viewer::DisplayMode>(view.property("tunnelDisplayMode").toInt()));
            view.set_mesh(data.source.solid.get().mesh,false);
            display_tunnel_wire(view,data.domain.box,mm_,0,true);
            return;
        }
        view.set_transient_edges({});
        publish_air(view,*data.solution,data.domain.box,data.domain,data.source.solid.get().mesh,data.mm,session_->display,
                    session_->air.speed,air_->state().density(),session_->displayed.lock()!=data.solution);
        session_->displayed=data.solution;
    }
#ifdef ZIMA_ENABLE_FEM_MESHER
    std::shared_ptr<const TunnelSolution> solution() const {
        const auto* data=result();
        const auto r=data?data->solution:nullptr;
        return r&&r->near_mm==near_->value()&&r->far_mm==far_->value()&&r->field.lift.has_value()==wake_->isChecked()?r:nullptr;
    }
    bool write_vtu(const QString& path) {
        const auto data=solution();
        if(!data||!current())return false;
        try {
            const auto bytes=ui::run_background_task([data,speed=speed_->value(),density=air_->state().density()] {
                std::ostringstream stream;
                flow::write_air_vtu(stream,data->mesh,data->field,speed,density);
                return std::move(stream).str();
            });
            if(current()) {
                QSaveFile file(path);
                const auto size=qint64(bytes.size());
                if(file.open(QIODevice::WriteOnly)&&file.write(bytes.data(),size)==size&&file.commit())return true;
            }
        } catch(const std::exception&) {}
        show_submission_error(tr("Cannot save the 3D flow field."));
        return false;
    }
#endif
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
    WindTunnelDialog(QWidget* parent,viewer::MeshView& view,const workspace::Workspace& live,const QString& selection,
                     const QString& path,const QMap<QString,QString>& translations,bool external=false,const std::string& saved_frame={})
        :AirSourcePlacement(external?tr("3D study – External air flow"):tr("CFD – Wind tunnel"),parent),external_(external),live_(live),id_(live.active_document_id()),view_(view),
          previous_camera_(view.camera_state()),previous_edges_(view.transient_edges()) {
        using R=viewer::ReferenceVisibility;
        for(auto kind:{R::Origins,R::Axes,R::Planes,R::Sketches}) {
            visibility_[kind]=view_.reference_visible(kind);
            if(!external_)view_.set_reference_visibility(kind,false);
        }
        connect(this,&QDialog::finished,this,[this] {
            for(const auto& [kind,visible]:visibility_)view_.set_reference_visibility(kind,visible);
            if(current()) {
                view_.set_transient_edges(std::move(previous_edges_));
                view_.set_camera_state(previous_camera_);
            }
        });
        setObjectName("windTunnelDialog");
        setProperty("externalAir",external_);
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({490,0});
        auto* layout=content_layout();
        if(external_) {
            pages_=new QTabWidget(this);
            layout->addWidget(pages_);
            auto* settings=new QWidget(pages_);
            pages_->addTab(settings,tr("External air flow"));
            layout=new QVBoxLayout(settings);
            auto* page=new QWidget(pages_);
            pages_->addTab(page,tr("Air source"));
            auto* frame_layout=new QVBoxLayout(page);
            auto* hint=new QLabel(tr("Flow follows local +Z. The source origin is the moment reference point."),page);
            hint->setWordWrap(true);frame_layout->addWidget(hint);
            install_source_frame(frame_layout,saved_frame);
            frame_layout->addStretch();
        }
        auto* grid=new QGridLayout;
        layout->addLayout(grid);
        const auto field=[&](int row,int col,const QString& title,QWidget* control,int columns=1) {
            auto* label=new QLabel(title,this);label->setBuddy(control);
            grid->addWidget(label,row,col*2);grid->addWidget(control,row,col*2+1,1,columns);
            grid->setColumnStretch(col*2+1,1);
        };
        profile_=new QComboBox(this);
        profile_->setObjectName("tunnelInletSketch");
        profile_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        profile_->addItem(tr("Automatic around the body"));
        source_=new QComboBox(this);
        source_->setObjectName("tunnelSource");
        source_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        field(0,0,tr("Solid body"),source_,3);
        try {collect(parent,selection.toStdString(),path.toStdString());}catch(const std::exception&){sources_.clear();source_->clear();}
        const auto* saved=session_&&session_->accepted?&*session_->accepted:nullptr;
        const auto initial=saved?saved->settings:flow::TunnelSettings{};
        if(!external_&&initial.inlet&&!profile_->currentIndex()) {
            const auto key=QString::fromStdString(initial.inlet->sketch_id);
            int i=profile_->findData(key);
            if(i<0) {
                i=profile_->count();
                profile_->addItem(tr("Missing sketch"),key);
            }
            profile_->setCurrentIndex(i);
        }
        if(external_) {profile_->hide();profile_->clear();profile_->addItem(tr("Automatic around the body"));}
        else field(1,0,tr("Inlet sketch"),profile_,3);
        const auto spin=[&](const char* id,double value,double low,double high,const QString& unit) {
            auto* s=new ui::DecimalDoubleSpinBox(this);
            s->setObjectName(id);s->setDecimals(2);s->setRange(low,high);s->setSuffix(unit);
            s->setValue(value);s->setKeyboardTracking(false);
            connect(s,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});return s;
        };
        speed_=spin("tunnelSpeed",saved?session_->air.speed:20.,.01,100.," m/s");
        length_=spin("tunnelLength",initial.inlet?initial.length_mm:7000.,.01,1.e7," mm");
        if(external_)length_->hide();else field(2,0,tr("Extrusion length"),length_);
        field(2,1,tr("Air speed"),speed_);
        export_=new QPushButton(tr("Export air volume…"),this);
        grid->addWidget(export_,10,0,1,2);
        azimuth_=spin("tunnelAzimuth",initial.azimuth_deg,-180.,180.,"°");
        elevation_=spin("tunnelElevation",initial.elevation_deg,-90.,90.,"°");
        if(external_){azimuth_->hide();elevation_->hide();}
        else {
            field(4,0,tr("Direction in XY"),azimuth_);
            field(4,1,tr("Tilt towards +Z"),elevation_);
        }
        reverse_=new QCheckBox(tr("Reverse direction"),this);
        reverse_->setObjectName("tunnelReverse");reverse_->setChecked(initial.reverse);
        grid->addWidget(reverse_,3,0,1,2);
        auto* key=new QLabel(QStringLiteral("<b style='color:#00ACC9'>▶ %1</b>   <b style='color:#E98B22'>▯ %2</b>")
            .arg(tr("Inlet"),tr("Outlet")),this);
        grid->addWidget(key,3,2,1,2);
        const auto gap=[&](const char* id,double value) {return spin(id,value,.01,1.e7," mm");};
        inlet_=gap("tunnelInlet",initial.inlet_mm);outlet_=gap("tunnelOutlet",initial.outlet_mm);
        side_=gap("tunnelSide",initial.side_mm);vertical_=gap("tunnelVertical",initial.vertical_mm);
        field(5,0,tr("Upstream"),inlet_);field(5,1,tr("Downstream"),outlet_);
        field(6,0,tr("Each side"),side_);field(6,1,tr("Above and below"),vertical_);
#ifdef ZIMA_ENABLE_FEM_MESHER
        const auto initial_solution=saved?saved->solution:nullptr;
        near_=gap("tunnelFine",initial_solution?initial_solution->near_mm:55.);
        far_=gap("tunnelCoarse",initial_solution?initial_solution->far_mm:480.);
        field(7,0,tr("Near body"),near_);field(7,1,tr("Outer mesh"),far_);
        solve_=new QPushButton(tr("Solve 3D flow"),this);solve_->setObjectName("tunnelSolve");
        grid->addWidget(solve_,9,2,1,2);
        connect(solve_,&QPushButton::clicked,this,[this]{solve_flow();});
        vtu_=new QPushButton(tr("Export flow…"),this);vtu_->setObjectName("tunnelExport");
        grid->addWidget(vtu_,10,2,1,2);
        connect(vtu_,&QPushButton::clicked,this,[this,translations] {
            const auto directory=parentWidget()->property("instanceWorkingDirectory").toString();
            const auto file=save_file(this,tr("Export flow…"),QDir(directory).filePath("Air.vtu"),
                                     tr("ParaView mesh (*.vtu)"),"vtu",translations);
            if(!file.isEmpty())write_vtu(file);
        });
        display_=new QComboBox(this);display_->setObjectName("tunnelDisplay");
        display_->addItems({tr("Geometry only"),tr("Speed section"),tr("Pressure section"),
                            tr("Mesh section"),tr("Surface pressure"),tr("Downwash section")});
        if(external_)display_->addItem(tr("Streamline speed"));
        display_->setCurrentIndex(int(external_?AirDisplay::Surface:
            saved&&session_->display.field!=AirDisplay::StreamSpeed?session_->display.field:AirDisplay::Speed));
        connect(display_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        field(8,0,tr("3D view"),display_);
        across_=spin("tunnelAcross",saved?session_->display.across:50.,.01,99.99," %");
        field(8,1,tr("Across tunnel"),across_);
        wake_=new QCheckBox(tr("Wing circulation and wake"),this);
        wake_->setObjectName("tunnelWake");
        paths_=new QCheckBox(tr("Show streamlines"),this);paths_->setObjectName("tunnelPaths");
        // An overlay is optional. Leave the pressure map unobstructed by default.
        paths_->setChecked(false);
        seeds_=new QSpinBox(this);seeds_->setObjectName("tunnelSeeds");seeds_->setRange(3,19);seeds_->setSingleStep(2);seeds_->setValue(7);
        connect(paths_,&QCheckBox::toggled,this,[this]{refresh();});
        connect(seeds_,&QSpinBox::valueChanged,this,[this]{refresh();});
        wake_->setChecked(!external_&&initial_solution&&initial_solution->field.lift.has_value());
        if(external_) {
            wake_->hide();
            grid->addWidget(paths_,9,0,1,2);
            field(2,0,tr("Seeds per side"),seeds_);
            area_=spin("tunnelRefArea",0.,0.,1.e10," m²");
            chord_=spin("tunnelRefLength",0.,0.,1.e8," m");
            for(auto* s:{area_,chord_}){s->setDecimals(6);s->setSpecialValueText(tr("Not specified"));}
            field(4,0,tr("Reference area"),area_);field(4,1,tr("Reference length"),chord_);
        } else {
            paths_->setObjectName({});seeds_->setObjectName({});
            paths_->hide();seeds_->hide();grid->addWidget(wake_,9,0,1,2);
        }
        connect(wake_,&QCheckBox::toggled,this,[this]{refresh();});
#endif
        air_=new AirControls(this,[this]{refresh();},true);layout->addWidget(air_);
        if(saved)air_->restore(session_->air);
        report_=new QLabel(this);report_->setObjectName("tunnelDimensions");report_->setWordWrap(true);
        layout->addWidget(report_);
#ifdef ZIMA_ENABLE_FEM_MESHER
        balance_=new QLabel(this);balance_->setWordWrap(true);balance_->setObjectName("tunnelBalance");
        layout->addWidget(balance_);
        auto* note=note_=new QLabel(this);
#else
        auto* note=new QLabel(tr("OK prepares the air volume for this session. Arrows show the inlet direction. STEP contains geometry only."),this);
#endif
        note->setWordWrap(true);layout->addWidget(note);
        connect(source_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        connect(reverse_,&QCheckBox::toggled,this,[this]{refresh();});
        connect(export_,&QPushButton::clicked,this,[this,translations] {
            const auto working=parentWidget()->property("instanceWorkingDirectory").toString();
            const auto path=save_file(this,tr("Export air volume…"),QDir(working).filePath("Tunnel.step"),
                                      tr("STEP (*.step)"),"step",translations);
            if(!path.isEmpty())write_step(path);
        });
        connect(profile_,&QComboBox::currentIndexChanged,this,[this]{resolve_profile();refresh();});
        resolve_profile();
        ready_=true;
        refresh();
    }
};
