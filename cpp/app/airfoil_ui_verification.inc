int verify_airfoil(QApplication& app,QWidget& owner,const std::function<bool(const QString&)>& open) try {
    const auto require=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    const auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);app.processEvents();};
    QTemporaryDir tmp;
    require(tmp.isValid(),"Temporary directory");
    const auto capture=qEnvironmentVariable("ZIMA_AIRFOIL_CAPTURE");
    auto* action=owner.findChild<QAction*>("airfoilFlowAction");
    require(action&&action->isEnabled(),"CFD menu");
    owner.resize(1280,900);
    owner.show();
    flush();
    QElapsedTimer timer;
    action->trigger();flush();
    auto* empty=owner.findChild<QDialog*>("airfoilDialog");
    require(empty&&empty->findChild<QComboBox*>("airfoilSource")->count()==0&&
            !empty->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled(),
            "No fabricated profile without a model");
    empty->reject();flush();
    const auto wing_file=[&](sketcher::Sketch sk,const QString& name,std::optional<document::FemElementOrder> order={},double half_span=250.) {
        auto part=document::PartDocument::create_default();
        part.physical_parameters["YOUNG_MODULUS"]="72.5";
        part.physical_parameter_units["YOUNG_MODULUS"]="GPa";
        part.physical_parameters["POISSON_RATIO"]="0.32";
        document::BodyHistoryGraph graph;
        const auto stock=document::create_origin_bound_body(graph,part.document_id,"Wing");
        auto feature=document::PartDocument::create_feature_container(sk.id);
        feature.placement=document::body_origin_attachment(stock);
        feature.name="Wing";
        feature.feature.symmetric=true;
        feature.feature.sides[0].length=half_span;
        if(half_span==4000.) {
            part.physical_parameters["THERMAL_EXPANSION_COEFFICIENT"]="0.000023";
            part.physical_parameter_units["THERMAL_EXPANSION_COEFFICIENT"]="1/K";
            part.physical_parameters["THERM_EXPANSION_REF_TEMPERATURE"]="20";
            part.physical_parameter_units["THERM_EXPANSION_REF_TEMPERATURE"]="C";
        }
        sk.owner_container_id=feature.id;
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.sketches.push_back(sk);
        part.history.push_back(feature);
        if(name=="NACA-0012-CFD") {
            for(bool pipe:{false,true}) {
                auto inlet=sketcher::Sketch::create_default();
                auto container=document::PartDocument::create_sketch_container();
                inlet.name=container.name=pipe?"Inlet Ø 10000":"Inlet 2400 × 10000";
                inlet.plane=sketcher::SketchPlane::YZ;inlet.plane_auto=false;
                inlet.owner_container_id=container.id;
                container.feature.sketch_id=inlet.id;
                container.placement.x=-2000.;
                container.placement.rotation_z=container.placement.absolute_rotation_z=5.;
                part.surface_wire_visibility[container.id]=false;
                if(pipe)(void)inlet.add_circle(0.,0.,5000.);
                else (void)inlet.add_rectangle(-1200.,-5000.,1200.,5000.);
                graph.insert({document::PartHistoryKind::Feature,container.id});
                part.sketches.push_back(inlet);
                part.history.push_back(container);
            }
        }
        part.set_body_history(graph);
        part.resolve_constructions();
        auto section=document::create_section();
        section.placement.rotation_x=-90.;
        section.placement.absolute_rotation_x=-90.;
        document::reframe_section(section);
        (void)section.sketch.add_segment(-100.,0.,1100.,0.);
        part.sections.push_back(section);
        auto calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
        require(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Wing extrusion");
        if(order) {
            const auto& surface=calculated.back().body_outputs.at(stock).get().mesh;
            const auto root=std::ranges::min(surface.vertices,{},&kernel::Vec3::z).z;
            document::FemCondition clamp;
            clamp.id="wing-clamp";clamp.name="Root";
            clamp.region=document::FemRegionKind::Surface;
            clamp.placement.reference_valid=true;
            for(std::size_t i=0;i<surface.triangle_references.size();++i) {
                const auto on_root=[&](unsigned j) {return std::abs(surface.vertices[surface.triangles[3*i+j]].z-root)<1.e-7;};
                if(!on_root(0)||!on_root(1)||!on_root(2))continue;
                const auto& face=surface.triangle_references[i];
                clamp.references={{face.owner_id,face.semantic_key,face.instance_path}};
                break;
            }
            require(!clamp.references.empty(),"Wing root");
            document::BodyHistory study;
            study.scope.id="wing-fem";study.name="Wing FEM";
            auto& def=study.fem.emplace();
            def.source_id=stock;def.conditions={clamp};
            def.mesh.maximum_size_mm=55.;def.mesh.minimum_size_mm=1.;
            def.mesh.order=*order;
            (void)graph.create_fem(study);
            graph.activate({});
            part.set_body_history(graph);
            calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
        }
        const auto file=tmp.filePath(name+".prtz");
        part.save(std::filesystem::u8path(file.toStdString()),calculated);
        const auto reopened=document::PartDocument::load(std::filesystem::u8path(file.toStdString()));
        const auto* saved=reopened.find_container(feature.id);
        require(saved&&saved->feature_kind==document::FeatureKind::Feature&&saved->feature.sketch_id==sk.id&&
                saved->feature.symmetric&&saved->feature.sides[0].length==half_span&&
                saved->placement.references==feature.placement.references,"Native Wing feature round trip");
        const auto& mesh=calculated.back().body_outputs.at(stock).get().mesh;
        const auto& vertices=mesh.vertices;
        if(name=="NACA-0012-8m") {
            std::set<std::string> halves;
            for(const auto& e:mesh.edges)if(e.reference.semantic_key.starts_with("generated:sharp-closure:")) {
                require(!e.parameter_seam&&e.points.size()>=2&&
                        std::abs(std::abs(e.points.front().z-e.points.back().z)-half_span)<1.e-6&&
                        std::ranges::all_of(e.points,[](auto p){return std::hypot(p.x-1000.,p.y)<1.e-6;}),
                        "Selectable straight trailing edge");
                halves.insert(e.reference.semantic_key);
            }
            require(halves.size()==2,"Both halves of the trailing edge have distinct references");
            const auto v=viewer::shaded_triangle_vertices(mesh);
            bool upper=false,lower=false;
            for(std::size_t i=0;i+17<v.size();i+=18) {
                if(v[i+2]==v[i+8]&&v[i+2]==v[i+14])continue;
                const auto y=v[i+1]+v[i+7]+v[i+13];
                for(auto j:{i,i+6,i+12})if(v[j]==1000.f&&std::abs(v[j+1])<1.e-6f) {
                    require(std::abs(v[j+4])>.9f&&y*v[j+4]>0,"Trailing edge preserves each skin normal");
                    (y>0?upper:lower)=true;
                }
            }
            require(upper&&lower,"Both skins reach the sharp closure");
        }
        const auto [lo,hi]=std::ranges::minmax_element(vertices,{},&kernel::Vec3::z);
        require(lo!=vertices.end()&&std::abs(lo->z+half_span)<1.e-5&&std::abs(hi->z-half_span)<1.e-5,
                "Symmetric Wing span");
        if(!capture.isEmpty())QFile::copy(file,capture+"/"+name+".prtz");
        return file;
    };
    auto sk=sketcher::Sketch::create_default();
    sketcher::set_equation(sk,{},flow::naca0012());
    sk.name="NACA 0012";
    require(open(wing_file(sk,"NACA-0012")),"Open wing");flush();
    timer.start();
    action->trigger();
    flush();
    QPointer<QDialog> dialog=owner.findChild<QDialog*>("airfoilDialog");
    auto* d=dynamic_cast<AirfoilDialog*>(dialog.data());
    require(d&&d->isVisible(),"Open flow");
    d->findChild<QComboBox*>("airfoilSource")->setCurrentIndex(0);flush();
    std::cout<<"First presentation "<<timer.elapsed()<<" ms"<<std::endl;
    auto* chart=dynamic_cast<TimeSeriesChart*>(d->findChild<QWidget*>("airfoilChart"));
    auto* mode=d->findChild<QComboBox*>("airfoilField");
    auto* angle=d->findChild<QDoubleSpinBox*>("airfoilAngle");
    auto* speed=d->findChild<QDoubleSpinBox*>("airfoilSpeed");
    auto* play=d->findChild<QAction*>("airfoilPlayAction");
    auto* slider=d->findChild<QSlider*>("airfoilTimeline");
    require(chart&&mode&&angle&&speed&&play&&slider,"Flow controls");
    const auto pressure=[&]{return chart->value(chart->lines.at(0));};
    const auto top=pressure();
    const auto bottom=chart->value(chart->lines.at(1));
    require(top<bottom,"Lift direction");
    auto* altitude=d->findChild<QDoubleSpinBox*>("airAltitude");
    altitude->setValue(11000.);
    require(std::abs(pressure()/top-.363918/1.225)<2.e-6,"Atmospheric pressure scaling");
    altitude->setValue(0.);
    mode->setCurrentIndex(3);
    require(chart->unit=="°C"&&std::abs(pressure()-(15.+top/(1.225*3.5*flow::Air::R)))<1.e-7,
            "Static temperature follows local kinetic energy");
    mode->setCurrentIndex(0);
    action->trigger();
    require(owner.findChildren<QDialog*>("airfoilDialog").size()==1,"Duplicate tool");
    timer.restart();
    angle->setValue(-5.);flush();
    std::cout<<"Change direction "<<timer.elapsed()<<" ms"<<std::endl;
    require(std::abs(pressure()-bottom)<1.e-5,"Reverse wind");
    angle->setValue(0.);
    require(std::abs(pressure()-chart->value(chart->lines.at(1)))<1.e-5,"Symmetry");
    angle->setValue(5.);
    timer.restart();
    speed->setValue(10.);flush();
    std::cout<<"Change speed "<<timer.elapsed()<<" ms"<<std::endl;
    require(std::abs(pressure()-.25*top)<1.e-5,"Pressure scaling");
    mode->setCurrentIndex(1);
    require(pressure()>10.&&chart->unit=="m/s","Surface speed");
    speed->setValue(100.);
    require(!play->isEnabled()&&chart->isHidden()&&!d->write_loads(tmp.filePath("invalid.csv")),"Air limit");
    speed->setValue(20.);
    chart->seek(60.);
    require(chart->time==60.&&play->isEnabled(),"Probe");
    play->trigger();
    QEventLoop loop;
    QTimer::singleShot(145,&loop,&QEventLoop::quit);
    loop.exec();
    require(slider->value()>0,"Playback");
    slider->setValue(780);
    require(play->isEnabled()&&slider->value()==780,"Seek and pause");
    d->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    require(dialog.isNull(),"Cancel flow");

    if(!capture.isEmpty()) {
        QFile txt(capture+"/NACA-0012.txt");
        require(txt.open(QIODevice::WriteOnly|QIODevice::Truncate),"Write equation");
        txt.write(curve_equation_text(flow::naca0012()));
    }
    auto* button=owner.findChild<QToolButton*>("cfdModeButton");
    require(button&&!button->isVisible()&&button->defaultAction()->isEnabled(),"CFD belongs in the Tree during Body editing");
    const auto enter_cfd=[&] {
        auto* tree=owner.findChild<QTreeWidget*>("documentTree");
        const auto group=[&]()->QTreeWidgetItem* {
            auto* groups=tree?model_tree_simulations(tree):nullptr;
            for(int i=0;groups&&i<groups->childCount();++i)
                if(auto* row=groups->child(i);row->data(0,Qt::UserRole+3)=="document-cfd")return row;
            return nullptr;
        };
        auto* row=group();
        require(row&&!row->icon(0).isNull(),"Missing CFD group");
        tree->setCurrentItem(row);tree->itemDoubleClicked(row,0);flush();
        require(group()&&group()->background(0).color()==QColor("#4DD811")&&button->isChecked(),"Activate CFD from Tree");
    };
    enter_cfd();
#ifdef ZIMA_ENABLE_FEM_MESHER
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EXTERNAL_AIR")) {
        owner.resize(1580,1060);flush();
        auto* flow_action=owner.findChild<QAction*>("externalFlowAction");
        auto* viewer=dynamic_cast<viewer::MeshView*>(owner.findChild<QWidget*>("modelWorkspace"));
        require(flow_action&&viewer,"External flow action and viewport");
        const auto folder=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/
            "www/0300-documentation/work-examples/10-CFD";
        for(auto name:{"NACA-0012-8m.prtz","NACA-0012-Ellipse-8m.prtz","NACA-0012-Delta-4m.prtz"}) {
            const auto file=tmp.filePath(name);
            require(QFile::copy(QString::fromStdString((folder/name).string()),file)&&open(file),"Open real air example");
            flush();enter_cfd();
            require(viewer->transient_context_mesh().axes.empty(),"Previous study origin leaked to another Part");
            using Visibility=viewer::ReferenceVisibility;
            for(auto v:{Visibility::Origins,Visibility::Points,Visibility::Axes,Visibility::Planes,Visibility::Sketches,Visibility::Dimensions})
                viewer->set_reference_visibility(v,v==Visibility::Origins);
            viewer->set_view_direction({.6,.8,1.},0.f,false,0);
            viewer->fit_all();flush();
            if(!capture.isEmpty())viewer->grab().save(capture+"/"+name+"-body.png");
            const auto show=[&] {
                flow_action->trigger();flush();
                auto* panel=dynamic_cast<WindTunnelDialog*>(owner.findChild<QDialog*>("windTunnelDialog"));
                require(panel&&panel->isVisible()&&panel->has_frame(),"Open external air study");
                return panel;
            };
            std::cout<<"External air "<<name<<std::endl;
            const auto pose=viewer->camera_state();
            const auto screen_probe=viewer->rect().center();
            const auto anchor0=viewer->camera_viewport_anchor();
            const auto centre_ray=viewer->ray_at(screen_probe);
            auto* panel=show();
            // The clipping range may move along the ray when the visible
            // mesh changes. A transverse shift moves the actual screen image.
            const auto stable_camera=[&](const char* stage) {
                const auto now=viewer->camera_state();
                for(int j=0;j<11;++j)if(std::abs(now[j]-pose[j])>1.e-5*std::max(1.f,std::abs(pose[j]))) {
                    std::cerr<<stage<<" camera "<<j<<" "<<pose[j]<<" -> "<<now[j]<<std::endl;
                    return false;
                }
                const auto ray=viewer->ray_at(screen_probe);
                if(centre_ray&&ray) {
                    const auto p=ray->first,q=centre_ray->first;
                    const auto d=ray->second;
                    const double along=(p.x-q.x)*d.x+(p.y-q.y)*d.y+(p.z-q.z)*d.z;
                    const double delta=std::hypot(p.x-q.x-along*d.x,p.y-q.y-along*d.y,p.z-q.z-along*d.z);
                    if(delta>.1) {
                        auto anchor=viewer->camera_viewport_anchor();
                        for(int j=0;j<4;++j)std::cerr<<anchor0[j]<<" -> "<<anchor[j]<<" ";
                        std::cerr<<stage<<" drift "<<delta<<" along "<<along<<std::endl;
                        std::cerr<<stage<<" shifted navigation origin by "<<std::hypot(p.x-q.x,p.y-q.y,p.z-q.z)<<std::endl;
                        return false;
                    }
                }
                return true;
            };
            bool held=stable_camera("open");
            require(!panel->findChild<QTabWidget*>()&&panel->findChild<QTableWidget*>("flowBodySource")->isVisible()
                    &&panel->findChild<QTableWidget*>("flowPlacementReferences")->isVisible()
                    &&panel->findChild<QDoubleSpinBox*>("tunnelSpeed")->isVisible(),"One page for the body, source and air");
            auto* field=panel->findChild<QTableWidget*>("flowBodySource");
            auto* sketch_button=panel->findChild<QPushButton*>("tunnelSketchButton");
            require(sketch_button&&sketch_button->isEnabled(),"Inlet Sketch button");
            require(viewer->transient_context_mesh().axes.size()==3,"Missing source Origin");
            if(!capture.isEmpty())panel->grab().save(capture+"/"+name+"-start.png");
            const auto click=[&](QWidget* target,QPointF p) {
                for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent ev(type,p,target->mapToGlobal(p),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                                   type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(target,&ev);flush();
                }
            };
            auto* tree0=owner.findChild<QTreeWidget*>("documentTree");
            if(!panel->body_active())click(field->viewport(),field->visualItemRect(field->item(0,2)).center());
            require(panel->body_active(),"Arm body in reference field");
            QTreeWidgetItem* body=nullptr;
            for(QTreeWidgetItemIterator it(tree0);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="part-body")body=*it;
            require(body,"Body row for source");tree0->scrollToItem(body);flush();
            click(tree0->viewport(),tree0->visualItemRect(body).center());
            require(!panel->body_active(),"Accept Body in Tree");
            click(field->viewport(),field->visualItemRect(field->item(0,2)).center());
            require(panel->body_active(),"Rearm body");
            for(int i=0;i<60&&panel->body_active();++i) {
                const auto p=QPointF(viewer->width()/2,viewer->height()/2)+QPointF((i%10-5)*10,(i/10-3)*10);
                if(!viewer->selection_candidates_at(p).empty())click(viewer,p);
            }
            require(!panel->body_active(),"Accept Body in View");
            auto* eye=field->findChild<QToolButton*>();
            const auto wire=viewer->transient_edges().size();
            require(eye&&eye->isEnabled(),"Body eye");
            eye->click();flush();require(viewer->transient_edges().size()>wire&&!panel->body_active(),"Inspect body wire");
            eye->click();flush();
            sketch_button->click();flush();
            require(!panel->isVisible(),"Inlet in Sketcher");
            auto* cancel=owner.findChild<QAction*>("cancelSketchAction");
            require(cancel&&cancel->isEnabled(),"Cancel private sketch");
            cancel->trigger();flush();
            require(panel->isVisible()&&panel->stored_inlet().empty(),"Cancel must discard automatic rectangle");
            held&=stable_camera("sketch");
            viewer->set_reference_visibility(Visibility::Planes,true);flush();
            auto* refs=panel->findChild<QTableWidget*>("flowPlacementReferences");
            click(refs->viewport(),refs->visualRect(refs->model()->index(0,1)).center());
            QTreeWidgetItem* yz=nullptr;
            for(QTreeWidgetItemIterator it(tree0);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="origin-reference"&&
                    (*it)->data(0,Qt::UserRole+5).toString().endsWith("plane:yz")&&(*it)->parent()&&
                    (*it)->parent()->parent()&&(*it)->parent()->parent()->data(0,Qt::UserRole+3)=="part-body"){yz=*it;break;}
            require(yz,"Origin YZ plane row");
            for(auto* p=yz->parent();p;p=p->parent())p->setExpanded(true);
            tree0->scrollToItem(yz);flush();
            require(!tree0->visualItemRect(yz).isEmpty(),"Visible plane row");
            const auto pos=tree0->visualItemRect(yz).center();
            require(tree0->itemAt(pos)==yz,"YZ item under cursor");
            click(tree0->viewport(),pos);
            if(!capture.isEmpty())panel->grab().save(capture+"/"+name+"-position.png");
            require(!nlohmann::json::parse(panel->stored_frame()).get<document::Placement>().references.empty(),"Accepted YZ plane");
            require(panel->set_inline_parameter_value("placement:reference_offset:0",-2150.),"Edit actual placement distance");
            flush();
            const auto placed=nlohmann::json::parse(panel->stored_frame()).get<document::Placement>();
            require(std::abs(std::abs(placed.x)-2150.)<.001,"Distance did not place the plane");
            for(auto p:viewer->transient_edges().at(4).points)
                require(std::abs(p.x-placed.x)<.001,"Automatic inlet not parallel to first selection");
            if(std::string_view(name)=="NACA-0012-8m.prtz") {
                auto source=panel->inlet_draft();
                require(source&&source->points.size()==4,"Seed placed inlet");
                sketch_button->click();flush();
                require(!panel->isVisible(),"Edit placed rectangle");
                if(!capture.isEmpty())viewer->grab().save(capture+"/"+name+"-sketch.png");
                // Look along the normal. Intersect each camera ray with the
                // sketch plane to locate the displayed corner independently.
                const auto plane_hit=[&](QPointF p) {
                    const auto [v,d]=viewer->ray_at(p).value();
                    const auto n=source->normal(),o=source->world_point(0.,0.);
                    const double t=((o.x-v.x)*n.x+(o.y-v.y)*n.y+(o.z-v.z)*n.z)/(d.x*n.x+d.y*n.y+d.z*n.z);
                    return source->local_point({v.x+t*d.x,v.y+t*d.y,v.z+t*d.z});
                };
                const auto axis=viewer->ray_at(viewer->rect().center()).value().second;
                require(std::abs(std::abs(axis.x)-1.)<1.e-6&&viewer->reference_visible(Visibility::Sketches),
                        "Private Sketch must face the viewer");
                const auto a=plane_hit({0,0}),b=plane_hit({100,0}),c=plane_hit({0,100});
                const auto& corner=source->points.at(2);
                const double x=corner.x-a[0],y=corner.y-a[1];
                const double det=(b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1]);
                const QPointF start(100*(x*(c[1]-a[1])-y*(c[0]-a[0]))/det,100*(y*(b[0]-a[0])-x*(b[1]-a[1]))/det);
                require(viewer->rect().contains(start.toPoint()),"Rectangle fits private Sketch view");
                const auto drag=[&](QPointF p,QEvent::Type kind,Qt::MouseButtons buttons) {
                    QMouseEvent ev(kind,p,viewer->mapToGlobal(p),kind==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);
                    QApplication::sendEvent(viewer,&ev);flush();
                };
                const auto to=start+QPointF(-72,23);
                drag(start,QEvent::MouseMove,Qt::NoButton);
                drag(start,QEvent::MouseButtonPress,Qt::LeftButton);
                drag((start+to)*.5,QEvent::MouseMove,Qt::LeftButton);
                drag(to,QEvent::MouseMove,Qt::LeftButton);
                drag(to,QEvent::MouseButtonRelease,Qt::NoButton);
                auto* finish=owner.findChild<QAction*>("finishSketchAction");
                require(finish&&finish->isEnabled(),"Inlet Sketch OK");
                finish->trigger();flush();
                require(panel->isVisible()&&!panel->stored_inlet().empty(),"Changed rectangle returned from Sketcher");
                const auto after=panel->inlet_draft();
                require(after&&after->points.size()==4&&std::abs(after->points.at(2).x-corner.x)>10.,
                        "Dragging resized the inlet");
                for(const auto& v:after->points)
                    require(std::abs(after->world_point(v.x,v.y).x-placed.x)<.001,"Offset of edited sketch");
                require(!viewer->reference_visible(Visibility::Sketches),"Restore hidden sketches");
                held&=stable_camera("after edit");
            }
            panel->arm_body();flush();
            panel->reject();flush();panel=show();
            auto* origin=panel->findChild<QPushButton*>("containerDefaultOriginButton");
            require(origin,"Air source whole origin");
            origin->click();flush();
            auto f=nlohmann::json::parse(panel->stored_frame()).get<document::Placement>();
            require(f.references.size()==5,"Whole Origin supplies three planes and an orientation");
            const auto shift=[&](double dz) {
                panel->findChild<QDoubleSpinBox*>("tunnelProfileOffset")->setValue(dz);flush();
                const auto& rim=viewer->transient_edges().at(4).points;
                for(auto v:rim)require(std::abs(v.z-dz)<1.e-6,"Whole Origin XY inlet offset");
                require(std::abs(viewer->transient_context_mesh().points.front().position.z-dz)<1.e-6,
                        "Origin did not follow offset");
            };
            shift(-5000.);shift(-4600.);
            require(origin->parentWidget()==panel->findChild<QPushButton*>("containerOriginSelectionButton")->parentWidget(),
                    "Default Origin belongs to the same placement row");
            if(!capture.isEmpty())panel->grab().save(capture+"/"+name+"-frame.png");
            panel->reject();flush();
            panel=show();
            require(nlohmann::json::parse(panel->stored_frame()).get<document::Placement>().references.empty(),
                    "Cancel must discard frame changes");
            auto* pick=panel->findChild<QComboBox*>("tunnelSource");
            require(pick&&pick->count()==1&&pick->currentIndex()==0,"Single calculated body");
            require(!panel->findChild<QComboBox*>("tunnelInletSketch")->isVisible()&&
                    !panel->findChild<QCheckBox*>("tunnelWake")->isVisible(),"No specialised wing controls");
            panel->findChild<QDoubleSpinBox*>("tunnelRefArea")->setValue(8.);
            panel->findChild<QDoubleSpinBox*>("tunnelRefLength")->setValue(1.);
            auto* solve=panel->findChild<QPushButton*>("tunnelSolve");
            const bool strip=std::string_view(name)=="NACA-0012-8m.prtz";
            if(strip) {
                auto draft=panel->inlet_draft();
                require(draft&&draft->points.size()==4&&std::abs(draft->world_point(0.,0.).x+2000.)<.001,
                        "Exact upstream plane and four rectangle corners");
                const auto n=draft->normal();
                require(std::abs(n.x-1.)<1.e-10,"Sketch is normal to flow");
                auto partial=sketcher::Sketch::create_default();
                partial.plane_offset=draft->plane_offset;
                (void)partial.add_rectangle(-900.,-800.,900.,800.);
                panel->set_inlet_sketch(std::move(partial));flush();
                require(solve->isEnabled(),"Partial wing can be solved");
            }
            timer.restart();solve->click();flush();
            held&=stable_camera("solve");
            auto data=panel->solution();
            require(bool(data)&&!data->field.lift,"Solve actual body without predefined wing");
            const auto box=panel->domain()->box;
            require(box.clipped==strip,"Lateral clipping only on strip");
            if(strip) {
                require(std::abs(box.high.z-box.low.z-1800.)<.001,"Sketch width carried to air mesh");
                for(const auto& v:data->mesh.nodes_mm)require(std::abs(v.z)<900.001,"Mesh outside strip");
            }
            require(std::abs(box.x.x-1.)<1.e-10,"Default source normal");
            const auto lines=flow::streamlines(data->mesh,data->field,box,7);
            require(lines.size()==49,"Actual body streamline seeds");
            for(const auto& l:lines)for(std::size_t j=0;j<l.cells.size();++j) {
                const auto& t=data->mesh.cells.at(l.cells[j]);
                for(const auto& v:{l.points_mm[j],l.points_mm[j+1]})for(int k=0;k<4;++k) {
                    const auto point=[&](int i){return data->mesh.nodes_mm[t[i%4]];};
                    const auto a=point(k+1),b=point(k+2),c=point(k+3);
                    const double nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
                    const double ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
                    const double nz=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
                    const auto dist=(v.x-a.x)*nx+(v.y-a.y)*ny+(v.z-a.z)*nz;
                    require(dist*(k%2?-1.:1.)<1.e-5*std::hypot(nx,ny,nz),"Streamline crossed a wall");
                }
            }
            std::cout<<"External solve "<<timer.elapsed()<<" ms, "<<data->mesh.cells.size()<<" T4, "
                     <<panel->findChild<QLabel*>("tunnelBalance")->text().toStdString()<<std::endl;
            auto* display=panel->findChild<QComboBox*>("tunnelDisplay");
            const bool colored=std::string_view(name).find("Ellipse")!=std::string_view::npos;
            auto* overlay=panel->findChild<QCheckBox*>("tunnelPaths");
            require(!overlay->isChecked(),"Pressure is clear by default");
            if(std::string_view(name).find("Delta")!=std::string_view::npos)overlay->click();
            display->setCurrentIndex(int(colored?AirDisplay::StreamSpeed:AirDisplay::Surface));
            const bool show_overlay=overlay->isChecked()&&!colored;
            require(panel->solution()==data&&!solve->isEnabled(),"Display must reuse field");
            if(!capture.isEmpty())panel->grab().save(capture+"/"+name+"-panel.png");
            panel->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            held&=stable_camera("publish");
            require(viewer->transient_context_mesh().axes.size()==3,"No Origin on pressure result");
            require(!viewer->triangle_scalar_field().empty()&&show_overlay==!viewer->transient_edges().empty(),"Publish on model");
            flush();
            if(!capture.isEmpty())viewer->grab().save(capture+"/"+name+"-view.png");
            auto* tree=owner.findChild<QTreeWidget*>("documentTree");
            QTreeWidgetItem* study=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="cfd-study")study=*it;
            require(study,"Study in CFD tree");
            QTreeWidgetItem* analysis{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="pressure-loads")analysis=*it;
            require(analysis,"No combined analysis");
            tree->itemDoubleClicked(analysis,0);flush();
            auto* summary=owner.findChild<QDialog*>("simulationAnalysisDialog");
            require(summary,"No pressure inspector");
            auto* select=summary->findChild<QCheckBox*>();
            require(select&&select->isEnabled(),"Missing pressure source");
            select->click();flush();
            require(summary->findChild<QLabel*>("combinedPressure")->text().contains("N·m"),"No load sum");
            summary->reject();flush();
            tree->setCurrentItem(study);tree->itemDoubleClicked(study,0);flush();
            panel=dynamic_cast<WindTunnelDialog*>(owner.findChild<QDialog*>("windTunnelDialog"));
            held&=stable_camera("edit");
            require(panel&&panel->has_frame()&&panel->solution()==data&&
                panel->findChild<QDoubleSpinBox*>("tunnelRefArea")->value()==8.,"Study accepts edit and retains results");
            if(!strip) {
                panel->findChild<QPushButton*>("containerDefaultOriginButton")->click();flush();
                panel->findChild<QDoubleSpinBox*>("tunnelProfileOffset")->setValue(-6000.);flush();
            }
            auto* ok=panel->buttons()->button(QDialogButtonBox::Ok);
            require(ok->isEnabled(),"Placed air source can be confirmed");
            ok->click();flush();
            require(held&&stable_camera("confirm"),"CFD changed camera");
            auto* save=owner.findChild<QAction*>("saveDocumentAction");
            require(save&&save->isEnabled(),"Study can be saved");
            save->trigger();flush();
            const auto part=document::PartDocument::load(std::filesystem::u8path(file.toStdString()));
            require(part.cfd_studies.size()==1,"One study remains after editing");
            const auto& study_row=part.cfd_studies.front();
            const auto stored=nlohmann::json::parse(study_row.settings.at("tunnelFrame")).get<document::Placement>();
            require(study_row.settings.contains("tunnelRectangle")==strip&&
                    stored.references.size()==(strip?0:5)&&study_row.settings.at("tunnelRefArea")=="8",
                    "Air source references and load settings survived native reopen");
        }
        return 0;
    }
#endif
    const auto* section=owner.findChild<QAction*>("createSectionAction");
    const auto buttons=owner.findChildren<QToolButton*>("applicationCommandButton");
    require(section&&std::ranges::any_of(buttons,[&](auto* b){return b->defaultAction()==action;})&&
            std::ranges::none_of(buttons,[&](auto* b){return b->defaultAction()==section&&b->isVisible();}),
            "CFD toolbar leaves section creation to Sections");
    auto* sheet=owner.findChild<QToolButton*>("sheetMetalModeButton");
    auto* femMode=owner.findChild<QToolButton*>("femModeButton");
    auto* modelingMode=owner.findChild<QToolButton*>("modelingModeButton");
    require(button->isChecked()&&button->isVisible()&&sheet&&!sheet->isVisible()&&
        femMode&&!femMode->isVisible()&&modelingMode&&!modelingMode->isVisible(),"Switch to CFD");
    modelingMode->click();flush();
    require(!button->isVisible()&&sheet->isVisible()&&modelingMode->isChecked(),"Restore Body toolbar");
    enter_cfd();
    for(const auto* lang:{"en","de","fr","it","pl","ru","cs"}) {
        QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",lang);
        cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
        cfg.sync();
        auto settings=ApplicationSettings::load(tmp.path());
        apply_application_translations(app,settings);
        action->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog&&dialog->isVisible(),"Reopen");
        auto* source=dialog->findChild<QComboBox*>("airfoilSource");
        require(source&&source->count()>=2,"Native profile");
        require(source->currentIndex()==1&&source->currentData(Qt::UserRole+1).isValid(),"Default to actual section");
        require(source->itemData(0).isValid()&&!dialog->findChild<QPushButton*>("airfoilSave")->isVisible(),
                "Only real geometry in new studies");
        source->setCurrentIndex(0);
        chart=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilChart"));
        require(chart&&!chart->isHidden()&&std::abs(pressure()-top)<1.e-5,"Saved sketch");
        require(source->count()==2,"Missing body section");
        timer.restart();
        source->setCurrentIndex(1);flush();
        require(!chart->isHidden()&&std::abs(pressure()-top)<.02,"Saved wing section");
        std::cout<<lang<<" section "<<timer.elapsed()<<" ms, pressure difference "<<pressure()-top<<" Pa"<<std::endl;
        for (const auto* theme:{"light","dark"}) {
            settings.theme=theme;
            apply_application_appearance(app,settings);flush();
            auto* field=dialog->findChild<QWidget*>("airfoilView");
            require(field&&field->isVisible()&&field->width()>=440,"Field layout");
            require((field->palette().base().color().lightness()<128)==(settings.theme=="dark"),"Live palette");
            if(!capture.isEmpty()) require(dialog->grab().save(capture+"/"+lang+"-"+theme+".png"),"Capture");
        }
        auto* field=dialog->findChild<QComboBox*>("airfoilField");
        field->setCurrentIndex(2);flush();
        require(field->currentText()==settings.qt_translations.value("Skin pressure"),"Pressure mode translation");
        const auto csv=tmp.filePath("panel.csv");
        require(dynamic_cast<AirfoilDialog*>(dialog.data())->write_loads(csv),"Write loads");
        QFile loads(csv);
        require(loads.open(QIODevice::ReadOnly),"Read loads");
        const auto lines=loads.readAll().trimmed().split('\n');
        require(lines.size()==193&&lines.front().contains("delta_p_MPa"),"Load headers");
        double fy=0.,mz=0.;
        for(int i=1;i<=192;++i) {
            const auto v=lines[i].split(',');
            require(v.size()==14&&v.at(1)==(i<=96?"upper":"lower"),"Surface identity");
            require(std::abs(v[9].toDouble()-1.e6*v[10].toDouble())<1.e-9,"Pressure units");
            fy+=v[12].toDouble();mz+=v[13].toDouble();
        }
        require(std::abs(fy-146.485)<.01&&std::abs(mz-38.402)<.01,"Load equilibrium");
        if(!capture.isEmpty()) {
            if(QString(lang)=="cs")QFile::copy(csv,capture+"/NACA-0012.csv");
            require(dialog->grab().save(capture+"/"+lang+"-skin.png"),"Skin capture");
            field->setCurrentIndex(1);flush();
            require(dialog->grab().save(capture+"/"+lang+"-speed.png"),"Speed capture");
            field->setCurrentIndex(3);flush();
            require(dialog->grab().save(capture+"/"+lang+"-air.png"),"Temperature capture");
            field->setCurrentIndex(1);
        }
        auto* transfer=dialog->findChild<QPushButton*>("airfoilFem");
        auto* solve=dialog->findChild<QPushButton*>("airfoilSolve");
        auto* vtu=dialog->findChild<QPushButton*>("airfoilVtu");
        auto* span=dialog->findChild<QDoubleSpinBox*>("airfoilSpan");
        auto* young=dialog->findChild<QDoubleSpinBox*>("airfoilYoung");
        auto* nu=dialog->findChild<QDoubleSpinBox*>("airfoilPoisson");
        auto* grid=dialog->findChild<QComboBox*>("airfoilResolution");
        auto* balance=dialog->findChild<QLabel*>("airfoilBalance");
        auto* assumptions=dialog->findChild<QLabel*>("airfoilAssumptions");
        auto* graph=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilDeflection"));
        require(transfer&&solve&&vtu&&span&&young&&nu&&grid&&balance&&assumptions&&graph,"FEM controls");
        transfer->click();flush();
        require(solve->isVisible()&&solve->isEnabled()&&!vtu->isEnabled()&&field->currentIndex()==2,"Pressure transfer");
        require(young->value()==72500.&&nu->value()==.32&&span->value()==500.,"Part elasticity and span");
        require(assumptions->text().contains(settings.qt_translations.value("Part material"))&&
            solve->text()==settings.qt_translations.value("Solve FEM"),"FEM localization");
        if(QString(lang)=="cs") {
            QTimer::singleShot(20,solve,&QPushButton::click);
            solve->click();flush();
            require(solve->isEnabled()&&!vtu->isEnabled()&&graph->isHidden(),"Cancel FEM solve");
        }
        timer.restart();
        solve->click();flush();
        std::cout<<lang<<" FEM "<<timer.elapsed()<<" ms, "<<balance->text().toStdString()<<std::endl;
        require(vtu->isEnabled()&&!solve->isEnabled()&&graph->isVisible()&&chart->isHidden(),"Solve wing FEM");
        require(graph->lines.size()==2&&graph->lines[0].y.size()==17&&graph->duration==500.&&
            graph->value(graph->lines[0])>0.&&graph->lines[0].name==settings.qt_translations.value("Leading edge – Y displacement"),
            "Span graph and translation");
        graph->seek(0.);
        require(graph->value(graph->lines[0])==0.&&graph->value(graph->lines[1])==0.,"Fixed root");
        graph->seek(500.);
        for(const auto* theme:{"light","dark"}) {
            settings.theme=theme;
            apply_application_appearance(app,settings);flush();
            if(!capture.isEmpty()) require(dialog->grab().save(capture+"/"+lang+"-fem-"+theme+".png"),"FEM capture");
        }
        auto* active=dynamic_cast<AirfoilDialog*>(dialog.data());
        if(QString(lang)=="cs") {
            const auto vtu_path=capture.isEmpty()?tmp.filePath("wing.vtu"):capture+"/NACA-0012.vtu";
            require(active->write_vtu(vtu_path)&&QFileInfo(vtu_path).size()>10000,"VTU output");
        }
        transfer->click();flush();
        require(chart->isVisible()&&graph->isHidden(),"Return to CFD plot");
        field->setCurrentIndex(0);
        transfer->click();flush();
        require(graph->isVisible()&&vtu->isEnabled()&&!solve->isEnabled(),"Display change keeps FEM");
        switch(lang[0]) {
        case 'c':source->setCurrentIndex(0);break;
        case 'e':dialog->findChild<QDoubleSpinBox*>("airfoilSpeed")->setValue(12.);break;
        case 'd':dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->setValue(-5.);break;
        case 'f':span->setValue(420.);break;
        case 'i':young->setValue(69000.);break;
        case 'p':nu->setValue(.27);break;
        case 'r':grid->setCurrentIndex(1);break;
        }
        require(graph->isHidden()&&solve->isEnabled()&&!vtu->isEnabled()&&!active->write_vtu(tmp.filePath("stale.vtu")),
            "Changed input left stale FEM results");
        const QPointF pt(2,2);
        QMouseEvent click(QEvent::MouseButtonDblClick,pt,owner.mapToGlobal(pt),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(&owner,&click);flush();
        require(dialog.isNull(),"Middle-button OK");
        auto* tree=owner.findChild<QTreeWidget*>("documentTree");
        QTreeWidgetItem* studies=nullptr;
        auto* groups=tree?model_tree_simulations(tree):nullptr;
        for(int i=0;groups&&i<groups->childCount();++i)
            if(auto* group=groups->child(i);group->data(0,Qt::UserRole+3)=="document-cfd")studies=group;
        require(studies&&studies->childCount()>0,"CFD definition absent in Tree");
        auto* study=studies->child(studies->childCount()-1);
        require(study->data(0,Qt::UserRole+3)=="cfd-study","Wrong CFD row");
        if(lang[0]=='e') {
            tree->setCurrentItem(study);tree->itemDoubleClicked(study,0);flush();
            dialog=owner.findChild<QDialog*>("airfoilDialog");
            require(dialog&&dialog->findChild<QDoubleSpinBox*>("airfoilSpeed")->value()==12.&&
                    dialog->findChild<QComboBox*>("airfoilSource")->currentIndex()==1,"CFD study reload");
            dialog->reject();flush();
        }
    }
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    require(owner.findChild<QAction*>("sketchAction")->isEnabled()&&
            owner.findChild<QAction*>("extrusionAction")->isEnabled(),"Restore Part commands");
    require(open(wing_file(sk,"NACA-0012-8m",{},4000.)),"Open 8 m wing");flush();
    enter_cfd();
    auto* tunnel_action=owner.findChild<QAction*>("windTunnelAction");
    require(tunnel_action&&tunnel_action->isEnabled(),"Tunnel command");
    const auto tunnel=[&] {
        timer.restart();tunnel_action->trigger();flush();
        dialog=owner.findChild<QDialog*>("windTunnelDialog");
        auto* panel=dynamic_cast<WindTunnelDialog*>(dialog.data());
        require(panel&&panel->isVisible(),"Open tunnel");
        require(panel->findChild<QComboBox*>("tunnelSource")->currentText()=="Wing","Real wing body");
        return panel;
    };
    auto* wing_action=owner.findChild<QAction*>("finiteWingAction");
    require(wing_action&&wing_action->isEnabled(),"3D study command");
    for(const auto* lang:{"en","de","fr","it","pl","ru","cs"}) {
        QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",lang);cfg.sync();
        auto settings=ApplicationSettings::load(tmp.path());
        apply_application_translations(app,settings);
        {
            auto* panel=tunnel();
#ifdef ZIMA_ENABLE_FEM_MESHER
            require(panel->findChild<QPushButton*>("tunnelSolve")->text()==settings.qt_translations.value("Solve 3D flow")&&
                    panel->findChild<QComboBox*>("tunnelDisplay")->itemText(1)==settings.qt_translations.value("Speed section"),
                    "Tunnel solver localization");
#endif
            auto* azimuth=panel->findChild<QDoubleSpinBox*>("tunnelAzimuth");
            auto* elevation=panel->findChild<QDoubleSpinBox*>("tunnelElevation");
            auto* inlet=panel->findChild<QDoubleSpinBox*>("tunnelInlet");
            auto* reverse=panel->findChild<QCheckBox*>("tunnelReverse");
            auto* scene=dynamic_cast<viewer::MeshView*>(owner.findChild<QWidget*>("modelWorkspace"));
            require(scene&&scene->isVisible()&&!scene->transient_edges().empty()&&azimuth&&elevation&&inlet&&reverse&&
                    reverse->text()==settings.qt_translations.value("Reverse direction"),"Tunnel controls");
            std::cout<<lang<<" tunnel open "<<timer.elapsed()<<" ms"<<std::endl;
            if(QString(lang)=="en") {
                require(!panel->domain(),"Preview calculated an air solid");
                const auto before=scene->camera_state();
                for(QPointF p:{QPointF(90,80),QPointF(130,100)}) {
                    const bool first=p.x()==90;
                    QMouseEvent ev(first?QEvent::MouseButtonPress:QEvent::MouseMove,p,scene->mapToGlobal(p),
                                   first?Qt::MiddleButton:Qt::NoButton,Qt::MiddleButton,Qt::NoModifier);
                    QApplication::sendEvent(scene,&ev);flush();
                }
                const QPointF end(130,100);
                QMouseEvent release(QEvent::MouseButtonRelease,end,scene->mapToGlobal(end),Qt::MiddleButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(scene,&release);flush();
                require(dialog&&scene->camera_state()!=before&&!panel->domain(),"Tunnel middle drag must only rotate");
                azimuth->setValue(0.);
                inlet->setValue(1500.);
                reverse->click();
                timer.restart();
                panel->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                require(!dialog,"Reverse tunnel confirmation");
                std::cout<<"Tunnel computation and OK "<<timer.elapsed()<<" ms"<<std::endl;
                panel=tunnel();
                const auto* air=panel->domain();
                require(air&&air->box.x.x==-1.&&std::abs(air->box.low.x+2500.)<.02&&
                    std::abs(air->box.high.x-4000.)<.02&&std::abs(air->box.high.z-air->box.low.z-10000.)<.02,
                    "Reverse tunnel exact limits");
                panel->findChild<QDoubleSpinBox*>("tunnelElevation")->setValue(35.);
                require(!panel->domain(),"Invalidate tilted domain");
                panel->reject();flush();
                panel=tunnel();
                require(panel->domain()&&panel->findChild<QDoubleSpinBox*>("tunnelElevation")->value()==0.,
                        "Tunnel Cancel preserved accepted domain");
                panel->findChild<QDoubleSpinBox*>("tunnelInlet")->setValue(2000.);
                panel->findChild<QDoubleSpinBox*>("tunnelAzimuth")->setValue(5.);
                panel->findChild<QCheckBox*>("tunnelReverse")->click();
                timer.restart();
                const auto path=(capture.isEmpty()?tmp.path():capture)+"/NACA-0012-tunnel.step";
                require(panel->write_step(path)&&QFileInfo(path).size()>10000,"Export tunnel STEP");
                const auto& d=*panel->domain();
                const auto& b=d.box;
                const double material=8.e9*1.2*(.2969/1.5-.126/2.-.3516/3.+.2843/4.-.1036/5.);
                std::cout<<"Tunnel STEP "<<timer.elapsed()<<" ms, material "<<d.material_mm3<<" mm3, "
                    <<b.high.x-b.low.x<<" x "<<b.high.z-b.low.z<<" x "<<b.high.y-b.low.y
                    <<" mm, air "<<d.air_mm3*1.e-9<<" m3"<<std::endl;
                require(std::abs(d.material_mm3-material)<material*1.e-4&&
                    std::abs(d.air_mm3+material-b.volume_mm3())<material*1.e-4&&
                    std::abs(b.x.y-std::sin(5.*std::numbers::pi/180.))<1.e-10,"NACA air volume");
                const auto shape=d.shape;
                panel->findChild<QDoubleSpinBox*>("tunnelSpeed")->setValue(30.);
                require(panel->domain()&&panel->domain()->shape==shape,"Speed reuses tunnel geometry");
                panel->findChild<QDoubleSpinBox*>("tunnelSpeed")->setValue(20.);
                const QPointF point(2,2);
                QMouseEvent click(QEvent::MouseButtonDblClick,point,owner.mapToGlobal(point),
                                  Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
                QApplication::sendEvent(&owner,&click);flush();
                require(!dialog,"Confirm exported tunnel with middle button");
                panel=tunnel();
                require(panel->domain()&&panel->domain()->shape==shape,"Reopen reused calculated tunnel");
            }
            require(panel->domain()&&panel->findChild<QLabel*>("tunnelDimensions")->text().contains("m³"),"Air domain");
            if(QString(lang)=="cs") {
                const auto shape=panel->domain()->shape;
                settings.theme="light";apply_application_appearance(app,settings);flush();
                const auto light=scene->grab().toImage();
                const auto light_panel=panel->palette().window().color();
                if(!capture.isEmpty())require(panel->grab().save(capture+"/cs-tunnel-light.png"),"Light tunnel");
                settings.theme="dark";apply_application_appearance(app,settings);flush();
                // view_theme() intentionally keeps the CAD background constant.
                // The dialog follows the desktop palette without rebuilding the air domain.
                const auto dark=scene->grab().toImage();
                require(panel->palette().window().color()!=light_panel&&!light.isNull()&&!dark.isNull()&&
                    light.pixelColor(2,2)==dark.pixelColor(2,2)&&panel->domain()->shape==shape,
                    "Tunnel palette without rebuild");
            }
            if(!capture.isEmpty())require(owner.grab().save(capture+"/"+lang+"-tunnel.png"),"Tunnel capture");
            panel->reject();flush();
            require(!dialog,"Close tunnel");
        }
        timer.restart();wing_action->trigger();flush();
        dialog=owner.findChild<QDialog*>("finiteWingDialog");
        auto* wing=dynamic_cast<FiniteWingDialog*>(dialog.data());
        require(wing&&wing->isVisible(),"Open 3D study");
        auto* plan=wing->findChild<QComboBox*>("wingPlan");
        require(plan->currentText()==settings.qt_translations.value("Rectangular wing"),"Planform localization");
        auto* source=wing->findChild<QComboBox*>("airfoilSource");
        auto* plot=dynamic_cast<TimeSeriesChart*>(wing->findChild<QWidget*>("wingChart"));
        auto* view=wing->findChild<QWidget*>("wingView");
        auto* expansion=wing->findChild<QLabel*>("wingExpansion");
        auto* height=wing->findChild<QDoubleSpinBox*>("airAltitude");
        auto* ambient=wing->findChild<QDoubleSpinBox*>("airTemperature");
        auto* air=wing->findChild<QComboBox*>("airMode");
        auto* material=wing->findChild<QDoubleSpinBox*>("wingBodyTemperature");
        auto* angle3=wing->findChild<QDoubleSpinBox*>("wingAngle");
        auto* speed3=wing->findChild<QDoubleSpinBox*>("wingSpeed");
        source->setCurrentIndex(0);
        require(source->count()==3&&plot&&plot->isVisible()&&!expansion->isVisible(),"3D profile choices");
        source->setCurrentIndex(1);flush();
        const double centre=plot->lines.at(0).y.front();
        require(std::abs(centre-126.27)<.02&&plot->duration==4000.&&expansion->isVisible(),"8 m root load and material");
        std::cout<<lang<<" 3D opening + sketch "<<timer.elapsed()<<" ms, "<<centre<<" N/m"<<std::endl;
        material->setValue(-30.);flush();
        require(expansion->text().contains(wing->locale().toString(-9.2,'g',5)),"Free expansion");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/"+lang+"-wing.png"),"Wing capture");
        auto* display=wing->findChild<QComboBox*>("wingField");
        const auto lift_image=view->grab().toImage();
        display->setCurrentIndex(1);flush();
        require(view->grab().toImage()!=lift_image&&plot->lines[0].y.front()==centre,"Section pressure");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/"+lang+"-wing-pressure.png"),"Wing pressure");
        display->setCurrentIndex(2);flush();
        require(display->currentText()==settings.qt_translations.value("Air temperature")&&
                wing->findChild<QLabel*>("wingNote")->text().contains(settings.qt_translations.value(
                    "Section estimate at the effective angle of attack.")),"3D air localization");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/"+lang+"-wing-air.png"),"Wing air");
        display->setCurrentIndex(0);
        source->setCurrentIndex(2);flush();
        require(std::abs(plot->lines.at(0).y.front()-centre)<.02,"3D section vs sketch");
        plot->seek(4000.);
        require(std::abs(plot->value(plot->lines[0]))<1.e-7,"3D tip load");
        if(QString(lang)!="cs"){wing->reject();flush();require(!dialog,"3D Cancel");continue;}
        source->setCurrentIndex(1);
        plot->seek(1000.);
        const auto csv=capture.isEmpty()?tmp.filePath("span.csv"):capture+"/NACA-0012-8m.csv";
        require(wing->write_csv(csv),"Span CSV");
        QFile loads(csv);require(loads.open(QIODevice::ReadOnly),"Read span loads");
        auto rows=loads.readAll().trimmed().split('\n');
        const auto row=rows.at(129).split(',');
        require(rows.size()==258&&row.size()==16&&std::abs(row[2].toDouble()-centre)<1.e-8&&
                std::abs(row[14].toDouble()-892.5996)<.002&&std::abs(row[15].toDouble()-17.15448)<.001,"Span integration");
        plan->setCurrentIndex(1);
        require(std::abs(plot->lines.at(0).y.front()-centre)>1.,"Elliptic load");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/cs-elliptic.png"),"Elliptic capture");
        const auto before=view->grab().toImage();
        const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton b) {
            QMouseEvent ev(type,p,view->mapToGlobal(p),b,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&ev);flush();
        };
        mouse(QEvent::MouseButtonPress,{100,100},Qt::LeftButton);
        timer.restart();
        mouse(QEvent::MouseMove,{145,135},Qt::NoButton);
        std::cout<<"3D rotation "<<timer.elapsed()<<" ms"<<std::endl;
        require(before!=view->grab().toImage(),"3D drag");
        mouse(QEvent::MouseButtonDblClick,{120,135},Qt::LeftButton);
        require(before==view->grab().toImage(),"Reset 3D camera");
        plan->setCurrentIndex(0);
        angle3->setValue(-5.);
        require(std::abs(plot->lines.at(0).y.front()+centre)<1.e-7,"Reverse incidence");
        angle3->setValue(0.);
        require(std::abs(plot->lines.at(0).y.front())<1.e-7,"3D symmetric zero");
        angle3->setValue(5.);
        height->setValue(11000.);
        require(ambient->value()==-56.5&&!ambient->isEnabled()&&material->value()==-30.,"Air vs body");
        speed3->setValue(95.);
        require(plot->isHidden()&&!wing->write_csv(tmp.filePath("invalid3.csv")),"High Mach");
        speed3->setValue(20.);
        air->setCurrentIndex(1);ambient->setValue(-10.);
        require(!height->isEnabled()&&std::abs(plot->lines[0].y.front()/centre-288.15/263.15)<1.e-8,"Manual air");
        wing->findChild<QDoubleSpinBox*>("wingSpan")->setValue(6000.);
        require(plot->duration==3000.,"Span edit");
        const QPointF pt(2,2);
        QMouseEvent click(QEvent::MouseButtonDblClick,pt,owner.mapToGlobal(pt),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(&owner,&click);flush();
        require(!dialog,"3D middle button");
    }
#ifdef ZIMA_ENABLE_FEM_MESHER
    auto* viewport=dynamic_cast<viewer::MeshView*>(owner.findChild<QWidget*>("modelWorkspace"));
    require(viewport,"Model viewer");
    const auto cad_count=viewport->mesh().triangles.size();
    const auto cad_mode=viewport->display_mode();
    {
        auto* panel=tunnel();
        auto* solve=panel->findChild<QPushButton*>("tunnelSolve");
        auto* fine=panel->findChild<QDoubleSpinBox*>("tunnelFine");
        auto* file=panel->findChild<QPushButton*>("tunnelExport");
        require(!file->isEnabled()&&solve->isEnabled(),"No field before solve");
        fine->setValue(550.);solve->click();
        require(!panel->solution()&&!file->isEnabled(),"Reject inverted sizing");
        fine->setValue(55.);
        QTimer::singleShot(0,solve,&QPushButton::click);
        solve->click();flush();
        require(!panel->solution()&&solve->isEnabled()&&!file->isEnabled(),"Stop discards draft computation");
        timer.restart();solve->click();flush();
        const auto data=panel->solution();
        require(data&&!solve->isEnabled()&&file->isEnabled(),"Solve air on 8 m wing");
        std::cout<<"3D UI solve "<<timer.elapsed()<<" ms, "<<data->mesh.cells.size()<<" cells, "
                 <<panel->findChild<QLabel*>("tunnelBalance")->text().toStdString()<<std::endl;
        if(!capture.isEmpty())require(panel->grab().save(capture+"/cs-flow-dialog.png"),"3D controls");
        fine->setValue(65.);
        require(!panel->solution()&&!file->isEnabled(),"Stale mesh disabled");
        fine->setValue(55.);
        auto* speed=panel->findChild<QDoubleSpinBox*>("tunnelSpeed");
        speed->setValue(25.);
        require(panel->solution()==data,"Speed reuses 3D solution");
        speed->setValue(20.);
        const auto path=(capture.isEmpty()?tmp.path():capture)+"/NACA-0012-8m-air.vtu";
        require(panel->write_vtu(path)&&QFileInfo(path).size()>100000,"Export 3D cells");
        const auto confirm=[&] {
            panel->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            require(!dialog&&viewport->property("tunnelDisplayMode").isValid()&&
                !viewport->triangle_scalar_field().empty(),"Normal model view field");
        };
        confirm();
        if(!capture.isEmpty()) {
            require(owner.grab().save(capture+"/cs-flow3d.png"),"3D speed view");
            require(viewport->grab().save(capture+"/NACA-0012-speed.png"),"Speed section");
        }
        const auto count=viewport->triangle_scalar_field().size();
        const auto before=viewport->triangle_scalar_field();
        const auto section_camera=viewport->camera_state();
        auto appearance=ApplicationSettings::load(tmp.path());
        for(const auto* theme:{"light","dark","light","dark"}) {
            appearance.theme=theme;apply_application_appearance(app,appearance);flush();
            require(viewport->triangle_scalar_field()==before,"Field survives theme change");
            if(!capture.isEmpty()&&appearance.theme=="light")
                require(owner.grab().save(capture+"/cs-flow3d-light.png"),"Light speed view");
        }
        require(count>100&&viewport->result_mesh_range().first_triangle>0,"Body and slice");
        for(auto mode:{AirDisplay::Vorticity,AirDisplay::QSurface,AirDisplay::Pressure,AirDisplay::Grid,AirDisplay::Surface}) {
            panel=tunnel();
            require(panel->solution()==data,"Reopen retained unit-speed field");
            auto* display=panel->findChild<QComboBox*>("tunnelDisplay");
            display->setCurrentIndex(display->findData(int(mode)));
            if(mode==AirDisplay::QSurface) {
                const auto& q=data->diagnostics().node_q;
                double peak=0;for(auto value:q)if(std::isfinite(value))peak=std::max(peak,value);
                auto* threshold=panel->findChild<QDoubleSpinBox*>("tunnelQ");
                require(threshold->isVisible()&&peak>0,"Q threshold");
                threshold->setValue(peak*20.*20.*.45);
            }
            confirm();
            if(mode==AirDisplay::QSurface||mode==AirDisplay::Vorticity) {
                require(data->rotation.has_value()&&!viewport->triangle_scalar_field().empty(),"Missing derived CFD layer");
                continue;
            }
            if(mode==AirDisplay::Surface)require(viewport->triangle_scalar_field().size()==data->field.skin.size(),
                                              "Body skin pressure");
            else require(viewport->triangle_scalar_field().size()==count&&viewport->camera_state()==section_camera,
                         "Consistent slice and camera");
            if(!capture.isEmpty())require(viewport->grab().save(capture+"/cs-flow-"+QString::number(int(mode))+".png"),
                                          "3D result view");
        }
        panel=tunnel();
        panel->findChild<QDoubleSpinBox*>("tunnelAzimuth")->setValue(10.);
        require(!panel->solution(),"Changed angle invalidates solution");
        panel->reject();flush();
        require(viewport->triangle_scalar_field().size()==data->field.skin.size(),"Cancel preserves result");
        panel=tunnel();
        panel->findChild<QComboBox*>("tunnelDisplay")->setCurrentIndex(int(AirDisplay::None));
        panel->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog&&viewport->triangle_scalar_field().empty()&&viewport->mesh().triangles.size()==cad_count,
                "Geometry only restores the CAD scene");
        panel=tunnel();
        require(panel->solution()==data,"Geometry only retains the solved field");
        panel->findChild<QComboBox*>("tunnelDisplay")->setCurrentIndex(int(AirDisplay::Pressure));
        panel->findChild<QDoubleSpinBox*>("tunnelAcross")->setValue(70.);
        confirm();
        require(std::abs(viewport->mesh().vertices.back().z-2000.)<.01,"Moved section");
        const auto initial=viewport->camera_state();
        panel=tunnel();
        panel->findChild<QComboBox*>("tunnelDisplay")->setCurrentIndex(int(AirDisplay::None));
        panel->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        require(viewport->camera_state()!=initial&&viewport->display_mode()==cad_mode,
                "Show tunnel bounds in the CAD display mode");
        panel=tunnel();
        panel->findChild<QComboBox*>("tunnelDisplay")->setCurrentIndex(int(AirDisplay::Pressure));
        confirm();
        require(viewport->camera_state()==initial,"Refit section after viewing the whole tunnel");
        viewport->fit_all();flush();
        require(viewport->camera_state()!=initial&&viewport->triangle_scalar_field().size()>100,"Navigate 3D result");
        panel=tunnel();
        panel->findChild<QCheckBox*>("tunnelWake")->click();
        require(!panel->solution(),"Wake invalidates non-lifting field");
        panel->findChild<QDoubleSpinBox*>("tunnelAcross")->setValue(50.);
        panel->findChild<QDoubleSpinBox*>("tunnelSpeed")->setValue(20.);
        panel->findChild<QPushButton*>("tunnelSolve")->click();flush();
        const auto lifting=panel->solution();
        require(lifting&&lifting->field.lift&&std::abs(lifting->field.lift->circulation_cl-.4554)<.002&&
            lifting->field.lift->pressure_cl>.3&&lifting->field.lift->pressure_cl<.55,"Positive lift on 8 m wing");
        const auto* balance=panel->findChild<QLabel*>("tunnelBalance");
        const auto original=balance->text();
        panel->findChild<QDoubleSpinBox*>("tunnelSpeed")->setValue(30.);
        require(lifting==panel->solution()&&original!=balance->text(),"Rescale lift");
        panel->findChild<QDoubleSpinBox*>("tunnelSpeed")->setValue(20.);
        panel->findChild<QComboBox*>("tunnelDisplay")->setCurrentIndex(int(AirDisplay::Downwash));
        if(!capture.isEmpty())require(panel->write_vtu(capture+"/NACA-0012-lifting.vtu")&&
            panel->grab().save(capture+"/cs-lift.png"),"Export lifting result");
        confirm();
        if(!capture.isEmpty())require(viewport->grab().save(capture+"/NACA-0012-lifting.png"),"Downwash");
        panel=tunnel();
        require(panel->solution()==lifting,"Reopen lifting result");
        panel->findChild<QCheckBox*>("tunnelWake")->click();
        require(!panel->solution(),"Wake off invalidates lifting field");
        panel->reject();flush();
    }
#endif
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
#ifdef ZIMA_ENABLE_FEM_MESHER
    require(!viewport->property("tunnelDisplayMode").isValid()&&viewport->triangle_scalar_field().empty()&&
            viewport->mesh().triangles.size()==cad_count&&viewport->display_mode()==cad_mode,"Restore model view");
#endif
    // Keep the 0012 vertical thickness and shift both sides by the
    // same parabolic mean line. Only camber changes in this comparison.
    auto equation=flow::naca0012();
    equation.parameters+="\ncamber = 0.02";
    equation.y+="+4*camber*chord*t*t*(1-t*t)";
    auto curved=sketcher::Sketch::create_default();
    sketcher::set_equation(curved,{},equation);
    curved.name="Parabolic camber 2%";
    const auto section_profile=flow::sketch_airfoil(curved,1.);
    const auto& middle=section_profile.stations.at(48);
    require(std::abs(.5*(middle.upper+middle.lower)-.02)<1.e-7,"Camber at midchord");
    require(open(wing_file(curved,"Wing-camber-2pct")),"Open cambered wing");flush();
    QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
    cfg.setValue("Application/Language","cs");cfg.sync();
    apply_application_translations(app,ApplicationSettings::load(tmp.path()));
    enter_cfd();action->trigger();flush();
    dialog=owner.findChild<QDialog*>("airfoilDialog");
    require(dialog,"Cambered wing study");
    auto* profile=dialog->findChild<QComboBox*>("airfoilSource");
    require(profile&&profile->count()==2,"Cambered section missing");
    profile->setCurrentIndex(1);
    dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->setValue(0.);
    dialog->findChild<QPushButton*>("airfoilFem")->click();
    dialog->findChild<QPushButton*>("airfoilSolve")->click();flush();
    auto* edge=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilDeflection"));
    require(edge&&edge->isVisible()&&edge->value(edge->lines[0])>0.,"Camber produced no deflection");
    std::cout<<"Cambered wing at zero: "<<dialog->findChild<QLabel*>("airfoilSummary")->text().toStdString()
        <<"  "<<dialog->findChild<QLabel*>("airfoilBalance")->text().toStdString()<<std::endl;
    if(!capture.isEmpty()) {
        const auto path=capture+"/Wing-camber-2pct";
        auto* active=dynamic_cast<AirfoilDialog*>(dialog.data());
        require(dialog->grab().save(path+".png")&&active->write_vtu(path+".vtu")&&active->write_loads(path+".csv"),"Cambered output");
        QFile txt(path+".txt");
        require(txt.open(QIODevice::WriteOnly|QIODevice::Truncate),"Cambered equation");
        txt.write(curve_equation_text(equation));
    }
    dialog->reject();flush();
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    require(open(wing_file(curved,"Wing-camber-2pct-8m",{},4000.)),"Open 8 m cambered sketch");flush();
    enter_cfd();
    {
        auto* panel=tunnel();
        require(!panel->domain(),"New Part inherited previous tunnel");
        panel->findChild<QDoubleSpinBox*>("tunnelAzimuth")->setValue(0.);
        panel->findChild<QDoubleSpinBox*>("tunnelElevation")->setValue(12.);
        panel->findChild<QDoubleSpinBox*>("tunnelSide")->setValue(1300.);
        panel->findChild<QDoubleSpinBox*>("tunnelVertical")->setValue(1150.);
        const auto path=(capture.isEmpty()?tmp.path():capture)+"/Wing-camber-2pct-tunnel.step";
        require(panel->write_step(path),"Export tilted tunnel");
        const auto& b=panel->domain()->box;
        const double tilt=12.*std::numbers::pi/180.;
        require(std::abs(b.x.z-std::sin(tilt))<1.e-9&&
                std::abs(b.high.z-b.low.z-(8000.*std::cos(tilt)+1000.*std::sin(tilt)+2600.))<.05,
                "Tilted wing width and lateral clearances");
        flush();
        if(!capture.isEmpty())require(panel->grab().save(capture+"/cs-tunnel-camber.png"),"Cambered tunnel");
        panel->reject();flush();
    }
    wing_action->trigger();flush();
    dialog=owner.findChild<QDialog*>("finiteWingDialog");
    require(dialog,"Cambered wing 3D");
    dialog->findChild<QDoubleSpinBox*>("wingAngle")->setValue(0.);
    auto* custom=dialog->findChild<QComboBox*>("airfoilSource");
    custom->setCurrentIndex(1);
    auto* distribution=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("wingChart"));
    const auto at_root=distribution->lines.at(0).y.front();
    require(at_root>40.&&at_root<80.,"Cambered profile at zero incidence");
    custom->setCurrentIndex(2);flush();
    std::cout<<"Cambered source count "<<custom->count()<<", root from sketch "<<at_root
        <<" N/m, from cut "<<distribution->lines.at(0).y.front()<<" N/m, visible "<<distribution->isVisible()
        <<", "<<dialog->findChild<QLabel*>("wingSummary")->text().toStdString()<<std::endl;
    require(distribution->isVisible()&&std::abs(distribution->lines.at(0).y.front()-at_root)<.03,
            "3D cambered sketch vs section");
    std::cout<<"Cambered wing 3D at zero: "<<dialog->findChild<QLabel*>("wingSummary")->text().toStdString()<<std::endl;
    if(!capture.isEmpty()) {
        const auto path=capture+"/Wing-camber-2pct-8m";
        dialog->findChild<QComboBox*>("wingField")->setCurrentIndex(1);flush();
        require(dialog->grab().save(path+".png")&&dynamic_cast<FiniteWingDialog*>(dialog.data())->write_csv(path+".csv"),
                "Custom cambered section");
    }
    dialog->reject();flush();
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    if(auto* generate=owner.findChild<QAction*>("femGenerateMeshAction")) {
        auto* attach=owner.findChild<QAction*>("femAirfoilAction");
        auto* clear=owner.findChild<QAction*>("femClearAirfoilAction");
        auto* solve=owner.findChild<QAction*>("femLinearStaticsAction");
        auto* result=owner.findChild<QAction*>("femShowDeformationAction");
        const auto mesh_wing=[&](const QString& name,document::FemElementOrder order) {
            require(open(wing_file(sk,name,order)),"Open FEM wing");flush();
            if(!generate->isEnabled()) {
                auto* tree=owner.findChild<QTreeWidget*>("documentTree");
                QTreeWidgetItem* item{};
                for(QTreeWidgetItemIterator it(tree);*it&&!item;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="part-body"&&(*it)->data(0,Qt::UserRole)=="wing-fem")item=*it;
                require(item,"Wing FEM row");
                for(auto* p=item->parent();p;p=p->parent())tree->expandItem(p);
                tree->scrollToItem(item);
                QTimer::singleShot(0,&owner,[&owner] {
                    auto* menu=owner.findChild<QMenu*>("partActivationMenu");
                    if(!menu)return;
                    auto* cmd=menu->findChild<QAction*>("activateBodyAction");
                    if(!cmd||!cmd->isEnabled()){menu->close();return;}
                    menu->setActiveAction(cmd);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);
                });
                tree->customContextMenuRequested(tree->visualItemRect(item).center());flush();
            }
            require(generate->isEnabled()&&attach&&clear&&solve&&result&&!attach->isEnabled(),"Mesh required first");
            timer.restart();generate->trigger();flush();
            std::cout<<"Wing mesh "<<timer.elapsed()<<" ms"<<std::endl;
            require(attach->isEnabled()&&!clear->isVisible(),"Generated mesh target");
        };
        mesh_wing("NACA-0012-FEM",document::FemElementOrder::Linear);
        if(!capture.isEmpty())owner.grab().save(capture+"/generated.png");
        for(const auto* lang:{"en","de","fr","it","pl","ru","cs"}) {
            cfg.setValue("Application/Language",lang);cfg.sync();
            const auto settings=ApplicationSettings::load(tmp.path());
            apply_application_translations(app,settings);
            attach->trigger();flush();
            dialog=owner.findChild<QDialog*>("airfoilDialog");
            require(dialog&&dialog->findChild<QCheckBox*>("airfoilExistingMesh")->isChecked(),"Study mesh choice");
            require(dialog->findChild<QCheckBox*>("airfoilExistingMesh")->text()==
                settings.qt_translations.value("Use existing FEM mesh – %1").arg("Wing FEM"),"Translated existing mesh");
            require(dialog->findChild<QLabel*>("airfoilBalance")->text()==settings.qt_translations.value(
                "Pressure stays on this mesh until removed or remeshed. It is not saved in the Part."),"Translated transient pressure");
            if(QString(lang)!="cs"){dialog->reject();flush();}
        }
        auto* src=dialog->findChild<QComboBox*>("airfoilSource");
        require(src->currentIndex()==1,"Select wing section");
        src->setCurrentIndex(-1);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(dialog&&!clear->isVisible(),"Reject missing profile on real mesh");
        src->setCurrentIndex(1);flush();
        require(dialog->findChild<QLabel*>("propertiesSubmitError")->isHidden(),"Stale profile error");
        if(!capture.isEmpty())require(dialog->grab().save(capture+"/mesh-cs.png"),"Mesh capture");
        timer.restart();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        std::cout<<"Transfer through section and solve "<<timer.elapsed()<<" ms"<<std::endl;

        require(!dialog&&clear->isVisible()&&solve->text().contains("CFD")&&result->isChecked(),"Solve generated mesh");
        if(!capture.isEmpty())require(owner.grab().save(capture+"/deformation-cs.png"),"Deformation capture");
        attach->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog,"Reopen transfer");
        dialog->reject();flush();
        require(clear->isVisible()&&result->isChecked(),"Cancel keeps load and solution");
        enter_cfd();action->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog,"Open CFD on generated mesh");
        dialog->findChild<QPushButton*>("airfoilFem")->click();
        dialog->findChild<QCheckBox*>("airfoilExistingMesh")->click();
        dialog->findChild<QComboBox*>("airfoilSource")->setCurrentIndex(1);
        dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->setValue(-5.);
        dialog->findChild<QComboBox*>("airMode")->setCurrentIndex(1);
        dialog->findChild<QDoubleSpinBox*>("airTemperature")->setValue(-15.);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog&&result->isChecked()&&clear->isVisible()&&solve->toolTip().contains("-5"),"Replace from CFD sketch");
        attach->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog&&dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->value()==-5.&&
                dialog->findChild<QComboBox*>("airMode")->currentIndex()==1&&
                dialog->findChild<QDoubleSpinBox*>("airTemperature")->value()==-15.&&
                dialog->findChild<QComboBox*>("airfoilSource")->currentIndex()==1,"Reopen actual load");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog&&result->isChecked(),"Reapply existing pressure");
        clear->trigger();flush();
        require(!clear->isVisible()&&!result->isEnabled()&&attach->isEnabled()&&!solve->text().contains("CFD"),"Remove and retain mesh");

        mesh_wing("NACA-0012-T10",document::FemElementOrder::Quadratic);
        attach->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog,"Quadratic target");
        timer.restart();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        std::cout<<"Quadratic transfer and solve "<<timer.elapsed()<<" ms"<<std::endl;
        require(!dialog&&result->isChecked()&&clear->isVisible(),"Solve T10 wing");
        if(!capture.isEmpty())require(owner.grab().save(capture+"/quadratic.png"),"T10 capture");
    }
    {
        require(open(wing_file(sk,"NACA-0012-CFD",{},4000.)),"Open tunnel example");flush();
        enter_cfd();
        auto* panel=tunnel();
        auto* profile=panel->findChild<QComboBox*>("tunnelInletSketch");
        require(profile&&profile->count()==3,"Offer two inlet sketches");
        auto* length=panel->findChild<QDoubleSpinBox*>("tunnelLength");
        auto* direction=panel->findChild<QCheckBox*>("tunnelReverse");
        auto* view=dynamic_cast<viewer::MeshView*>(owner.findChild<QWidget*>("modelWorkspace"));
        for(int i:{1,2}) {
            profile->setCurrentIndex(i);flush();
            require(length->isEnabled()&&!panel->findChild<QDoubleSpinBox*>("tunnelAzimuth")->isEnabled()&&
                    !view->transient_edges().empty(),"Sketch controls and wire");
            const auto key=capture.isEmpty()?tmp.path():capture;
            require(panel->write_step(key+"/inlet-"+QString::number(i)+".step"),"Sketch tunnel domain");
            const auto* air=panel->domain();
            require(air&&air->box.circular==(i==2)&&std::abs(air->box.x.x-std::cos(5.*std::numbers::pi/180.))<1.e-9&&
                    std::abs(air->box.high.x-air->box.low.x-7000.)<.001,"Sketch normal and length");
            length->setValue(1000.);
            require(!panel->domain()&&!panel->write_step(key+"/short.step"),"Reject a tunnel missing the wing");
            length->setValue(7000.);
            direction->click();
            require(!panel->domain()&&!panel->write_step(key+"/back.step"),"Reverse away from the wing");
            direction->click();flush();
            require(panel->domain(),"Return to matching geometry");
            if(!capture.isEmpty())require(owner.grab().save(capture+"/inlet-"+QString::number(i)+".png"),"Sketch tunnel capture");
        }
        panel->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog&&!view->transient_edges().empty(),"Confirmed geometry stays visible");
        if(!capture.isEmpty())require(view->grabFramebuffer().save(capture+"/wing-tunnel.png"),"Wing example image");
        const auto camera=view->camera_state();
        panel=tunnel();
        require(panel->domain()&&panel->domain()->box.circular,"Restore accepted sketch");
        panel->findChild<QComboBox*>("tunnelInletSketch")->setCurrentIndex(0);
        panel->reject();flush();
        require(view->camera_state()==camera&&!view->transient_edges().empty(),"Restore tunnel after Cancel");
        owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
        require(view->transient_edges().empty(),"Leave CFD geometry");
    }
    auto assembly=assembly::AssemblyDocument::create_default();
    sk.owner_container_id.clear();
    assembly.insert_sketch(sk);
    auto open_profile=sketcher::Sketch::create_default();
    (void)open_profile.add_segment(0.,0.,100.,0.);
    assembly.insert_sketch(open_profile);
    const auto top_file=tmp.filePath("Layout.asmz");
    assembly.save(std::filesystem::u8path(top_file.toStdString()));
    require(open(top_file),"Open layout");flush();
    enter_cfd();
    require(button->isChecked(),"Assembly CFD");
    action->trigger();flush();
    dialog=owner.findChild<QDialog*>("airfoilDialog");
    require(dialog,"Assembly study");
    auto* layout=dialog->findChild<QComboBox*>("airfoilSource");
    chart=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilChart"));
    require(layout&&layout->count()==2&&chart,"Layout sketches");
    layout->setCurrentIndex(1);
    require(chart->isHidden()&&!dialog->findChild<QPushButton*>("airfoilExport")->isEnabled(),"Invalid open profile");
    layout->setCurrentIndex(0);
    require(!chart->isHidden()&&std::abs(pressure()-top)<1.e-5,"Assembly profile");
    dialog->reject();flush();
    tunnel_action->trigger();flush();
    dialog=owner.findChild<QDialog*>("windTunnelDialog");
    require(dialog&&!dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled(),
            "Sketch-only layout has no wind tunnel solid");
    dialog->reject();flush();

    auto rig=assembly::AssemblyDocument::create_default();
    const auto path=std::filesystem::u8path(tmp.filePath("NACA-0012-8m.prtz").toStdString());
    std::vector<kernel::BodyResult> boundaries;
    const auto stock=document::PartDocument::load(path,&boundaries);
    require(!boundaries.empty(),"8 m calculated Part");
    for(double z:{0.,9500.}) {
        auto wing=assembly::AssemblyDocument::create_part_occurrence(z?"Right":"Left",stock.document_id,path,boundaries.back());
        wing.placement.z=z;
        rig.components.push_back(std::move(wing));
    }
    const auto file=tmp.filePath("WingRig.asmz");
    rig.save(std::filesystem::u8path(file.toStdString()));
    require(open(file),"Open assembly wing rig");flush();
    button->click();flush();
    auto* tree=owner.findChild<QTreeWidget*>("documentTree");
    require(tree,"Assembly tree");
    QTreeWidgetItemIterator it(tree);
    while(*it&&(*it)->data(0,Qt::UserRole).toString().toStdString()!=rig.components[1].occurrence_id)++it;
    require(*it,"Second wing tree row");
    tree->setCurrentItem(*it);flush();
    auto* external_action=owner.findChild<QAction*>("externalFlowAction");
    require(external_action,"3D assembly study action");
    external_action->trigger();flush();
    dialog=owner.findChild<QDialog*>("windTunnelDialog");
    auto* rig_panel=dynamic_cast<WindTunnelDialog*>(dialog.data());
    require(rig_panel&&!rig_panel->domain(),"Assembly session");
    auto* solids=rig_panel->findChild<QComboBox*>("tunnelSource");
    require(solids&&solids->count()==2,"Both placed wing instances available");
    require(solids->itemText(0)!=solids->itemText(1),"Distinct repeated occurrence labels");
    const auto row=[&](int i) {
        const auto key=assembly::InstancePath{}.child(rig.components.at(i).occurrence_id).encoded();
        return solids->findData(QString::fromStdString(key));
    };
    require(row(1)>=0&&solids->currentIndex()==row(1),"Preselect exact occurrence from Tree");
    require(rig_panel->write_step(tmp.filePath("Right.step")),"Export second occurrence");
    const auto& rig_box=rig_panel->domain()->box;
    require(std::abs(rig_box.low.z-4500.)<.02&&std::abs(rig_box.high.z-14500.)<.02,"Assembly frame preserved");
#ifdef ZIMA_ENABLE_FEM_MESHER
    rig_panel->findChild<QDoubleSpinBox*>("tunnelFine")->setValue(80.);
    rig_panel->findChild<QPushButton*>("tunnelSolve")->click();flush();
    require(rig_panel->solution()&&rig_panel->solution()->field.inlet_m2>20.,"Assembly occurrence solve");
#endif
    solids->setCurrentIndex(row(0));
#ifdef ZIMA_ENABLE_FEM_MESHER
    require(!rig_panel->solution(),"Other occurrence invalidates flow");
#endif
    require(solids->currentIndex()>=0&&!rig_panel->domain(),"Assembly instance change invalidates air volume");
    dialog->reject();flush();
    std::cout<<"Airfoil GUI, wind tunnel, assembly, pressure, playback, themes and localization passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Airfoil verification: "<<e.what()<<std::endl;
    return 1;
}
