// Included in the navigation verification's anonymous namespace.
template<class RenderFrame> void verify_active_part_selection(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&] {
        application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();render_frame();
    };
    auto* filters=window.findChild<QComboBox*>("selectionFilterCombo");
    auto* tree=window.findChild<QTreeWidget*>("documentTree");check(filters&&tree,"Ordinary selection controls missing");
    const auto path=window.active_occurrence_path_for_test();check(!path.empty(),"Ordinary selection requires an active Part occurrence");
    const auto before=window.execute_console_command("documents").data;
    const auto camera=view.camera_state();const int initial_filter=filters->currentIndex();
    const auto calculations=kernel::body_calculation_count.load();
    const auto publications=view.base_mesh_revision();
    const auto sample=[&](const std::string& name,auto operation) {
        QThreadPool::globalInstance()->waitForDone();QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Assembly ordinary Part "<<name<<" ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,"Ordinary selection calculated material");
        check(view.base_mesh_revision()==publications,"Ordinary selection republished material");
        check(window.execute_console_command("documents").data==before,"Ordinary selection changed document state");
    };
    const auto mouse=[&](QPointF pixel,Qt::MouseButton button) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);
        }
    };
    // Find a real planar material face, then aim actual mouse events at its
    // centre and at native edge/point supports of the same exact occurrence.
    kernel::Vec3 centre{},normal{},up{};double best{};
    const auto& mesh=view.mesh();
    for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
        const auto& ref=mesh.triangle_references[i];
        if(ref.instance_path!=path||!ref.surface||ref.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
        const auto a=mesh.vertices.at(mesh.triangles.at(3*i)),b=mesh.vertices.at(mesh.triangles.at(3*i+1)),c=mesh.vertices.at(mesh.triangles.at(3*i+2));
        const kernel::Vec3 u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
        const kernel::Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
        const double area=std::hypot(n.x,n.y,n.z);if(area<=best)continue;
        best=area;centre={(a.x+b.x+c.x)/3.,(a.y+b.y+c.y)/3.,(a.z+b.z+c.z)/3.};
        normal={n.x/area,n.y/area,n.z/area};up=u;
    }
    check(best>0,"Ordinary Part fixture has no planar material face");
    const auto distance_from_centre=[&](kernel::Vec3 p){return std::hypot(p.x-centre.x,p.y-centre.y,p.z-centre.z);};
    std::optional<kernel::Vec3> edge_point,point;double nearest_edge=1e100,nearest_point=1e100;
    for(const auto& edge:mesh.original_references.edges) {
        if(edge.reference.instance_path!=path||edge.reference.semantic_key.starts_with("origin:")||edge.points.size()<2)continue;
        const auto& a=edge.points[0];const auto& b=edge.points[1];
        const kernel::Vec3 middle{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5};
        if(const auto d=distance_from_centre(middle);d<nearest_edge){nearest_edge=d;edge_point=middle;}
    }
    // This representative leaf is an imported STEP Part. Use a real native
    // topological vertex, not an Origin/feature marker or a reference-only
    // derived midpoint that ordinary selection intentionally does not offer.
    for(const auto& item:mesh.original_references.points)
        if(item.reference.instance_path==path&&item.reference.semantic_key.starts_with("step:vertex:"))
            if(const auto d=distance_from_centre(item.position);d<nearest_point){nearest_point=d;point=item.position;}
    check(edge_point&&point,"Ordinary Part fixture has no native edge/point support");
    const std::array positions{centre,*edge_point,*point};
    const std::array modes{viewer::SelectionFilter::Faces,viewer::SelectionFilter::Curves,viewer::SelectionFilter::Points};
    const std::array kinds{viewer::CandidateKind::Face,viewer::CandidateKind::Edge,viewer::CandidateKind::Vertex};
    const std::array names{"face","edge","point"};
    for(std::size_t i=0;i<modes.size();++i) {
        view.clear_selection();sample(std::string(names[i])+"-filter",[&]{filters->setCurrentIndex(static_cast<int>(modes[i]));});
        const auto p=positions[i];const double distance=std::max(100.,std::sqrt(best)*3.);
        view.set_camera_frame({p.x+normal.x*distance,p.y+normal.y*distance,p.z+normal.z*distance},
            {-normal.x,-normal.y,-normal.z},up,viewer::ProjectionMode::Orthographic,distance,45.);flush();
        const QPointF pixel(view.width()*.5,view.height()*.5);
        std::vector<viewer::ViewerCandidate> offers;
        sample(std::string(names[i])+"-query",[&]{offers=view.selection_candidates_at(pixel);});
        check(!offers.empty(),"Ordinary active Part offers no candidate at its native geometry");
        for(const auto& offer:offers)check(offer.instance_path==path,"Ordinary active Part offered a foreign occurrence");
        const auto selected=std::ranges::find(offers,kinds[i],&viewer::ViewerCandidate::kind);
        check(selected!=offers.end(),"Global type filter did not offer the requested native geometry kind");
        QMouseEvent move(QEvent::MouseMove,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        sample(std::string(names[i])+"-hover",[&]{QApplication::sendEvent(&view,&move);});
        // Exercise RMB even when the desired support is the first offer.
        sample(std::string(names[i])+"-cycle-first",[&]{mouse(pixel,Qt::RightButton);});
        for(std::size_t cycle=0;cycle<offers.size()&&view.hovered_candidate()!=*selected;++cycle)
            sample(std::string(names[i])+"-cycle",[&]{mouse(pixel,Qt::RightButton);});
        check(view.hovered_candidate()==*selected,"Ordinary mouse cycling lost the requested support identity");
        sample(std::string(names[i])+"-confirm",[&]{mouse(pixel,Qt::LeftButton);});
        const auto confirmed=view.confirmed_candidate();
        check(confirmed&&confirmed->instance_path==path,"Ordinary mouse confirmation selected a foreign occurrence");
        check(confirmed->kind==selected->kind&&confirmed->owner_id==selected->owner_id&&
            confirmed->semantic_key==selected->semantic_key&&confirmed->geometry==selected->geometry,
            "Tree synchronization replaced the exact filtered support needed by command preselection");
        const bool synchronized=std::ranges::any_of(tree->selectedItems(),[&](const auto* item) {
            std::string item_path;
            for(auto* row=item;row&&item_path.empty();row=row->parent())
                item_path=row->data(0,Qt::UserRole+1).toString().toStdString();
            return item_path==path&&item->data(0,Qt::UserRole).toString().toStdString()==confirmed->owner_id;
        });
        if(!synchronized) {
            std::cerr<<"Ordinary selection confirmed owner="<<confirmed->owner_id<<" path="<<confirmed->instance_path<<'\n';
            for(const auto* item:tree->selectedItems())std::cerr<<"Ordinary selected Tree owner="<<item->data(0,Qt::UserRole).toString().toStdString()
                <<" role="<<item->data(0,Qt::UserRole+3).toString().toStdString()<<'\n';
        }
        check(synchronized,"Ordinary View selection did not synchronize its owning feature/occurrence in the Tree");
    }
    view.clear_selection();filters->setCurrentIndex(initial_filter);view.set_camera_state(camera);flush();
    std::cout<<"Assembly ordinary Part face/edge/point mouse hover, cycle, confirmation, exact occurrence and Tree synchronization passed; no calculation or document mutation\n";
}
