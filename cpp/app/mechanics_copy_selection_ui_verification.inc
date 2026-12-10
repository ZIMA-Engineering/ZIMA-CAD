// Reproduce command source picking on an isolated, already calculated Part.
static int verify_mechanics_copy_selection(QApplication& application,
        zima::app::AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* widget,QPointF point,Qt::MouseButton button=Qt::LeftButton) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,point,QPointF(widget->mapToGlobal(point.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);flush();
        }
    };
    try {
        const auto source=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_COPY_MECHANICS_FILE").toStdWString());
        const auto file=directory/"mechanics-copy.prtz";
        std::filesystem::copy_file(source,file,std::filesystem::copy_options::overwrite_existing);
        const auto initial=document::PartDocument::load(file);
        window.resize(1600,1000);window.show();
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"Mechanical copy fixture cannot open");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{
            {"command","body.activate"},{"arguments",{{"body",initial.body_history.active_body_id()}}}}.dump())).ok,
            "Mechanical copy Body cannot activate");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        check(tree&&view,"Mechanical copy Tree/View missing");
        const auto row=[&](const std::string& id)->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
            return nullptr;
        };
        const auto owner=[&](const std::string& id) {
            const auto* feature=initial.find_container(id);
            return feature&&!feature->mechanics_binding().parent_id.empty()?feature->mechanics_binding().parent_id:id;
        };
        const auto project=[&](kernel::Vec3 point) {
            const auto center=view->ray_at({view->width()*.5,view->height()*.5});check(center.has_value(),"Copy camera ray missing");
            const auto normal=center->second;
            const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
            const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
            const auto hit=[&](QPointF screen) {
                const auto ray=view->ray_at(screen);check(ray.has_value(),"Copy projection ray missing");
                const double t=dot(sub(point,ray->first),normal)/dot(ray->second,normal);
                return kernel::Vec3{ray->first.x+t*ray->second.x,ray->first.y+t*ray->second.y,ray->first.z+t*ray->second.z};
            };
            const auto origin=hit({0,0}),u=sub(hit({100,0}),origin),v=sub(hit({0,100}),origin),r=sub(point,origin);
            const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
            return QPointF(100*(dot(r,u)*vv-dot(r,v)*uv)/det,100*(dot(r,v)*uu-dot(r,u)*uv)/det);
        };
        bool all=true;
        for(const bool pattern:{true,false})for(const auto kind:{document::FeatureKind::MechKeyway,
                document::FeatureKind::MechSpline,document::FeatureKind::MechGroove}) {
            const auto found=std::ranges::find(initial.history,kind,&document::HistoryContainer::feature_kind);
            check(found!=initial.history.end(),"Mechanical copy fixture is missing a requested feature");
            const auto id=found->id;
            tree->clearSelection();view->clear_selection();
            const auto before=window.execute_console_command("documents").data;
            const auto calls=kernel::body_calculation_count.load();
            window.findChild<QAction*>(pattern?"patternAction":"mirrorAction")->trigger();flush();
            auto* dialog=dynamic_cast<app::DerivedCopyDialog*>(window.findChild<QDialog*>(pattern?"patternDialog":"mirrorDialog"));
            check(dialog,"Mechanical copy dialog missing");
            dialog->move(window.width()-dialog->width()-8,8);flush();
            auto* table=dialog->findChild<QTableWidget*>("mirrorReferences");
            const auto arm=[&] {
                click(table->viewport(),table->visualItemRect(table->item(0,1)).center());
                check(dialog->active_input()==app::DerivedCopyDialog::first_source_field,"Source field did not arm");
            };
            arm();auto* feature_row=row(id);check(feature_row,"Mechanical source Tree row missing");
            tree->scrollToItem(feature_row);flush();click(tree->viewport(),tree->visualItemRect(feature_row).center());
            check(dialog->derived_copy.source_ids==std::vector<std::string>{id},"Tree did not select the complete mechanical source");
            arm();dialog->move(8,8);view->fit_all();flush();
            const auto camera=view->camera_state();
            const auto wanted=[&](const auto& candidate) {
                return candidate.kind==viewer::CandidateKind::Container&&owner(candidate.owner_id)==id&&candidate.instance_path.empty();
            };
            std::optional<QPointF> position;
            for(const auto* edges:{&view->mesh().edges,&view->mesh().original_references.edges})
                for(const auto& edge:*edges) {
                    if(position||edge.parameter_seam||(owner(edge.reference.owner_id)!=id&&owner(edge.display_owner_id)!=id))continue;
                    for(std::size_t i=1;i<edge.points.size()&&!position;++i) {
                        const auto a=edge.points[i-1],b=edge.points[i];
                        const auto pixel=project({(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5});
                        if(view->rect().contains(pixel.toPoint())&&
                            !dialog->geometry().contains(view->mapTo(&window,pixel.toPoint()))&&
                            std::ranges::any_of(view->selection_candidates_at(pixel),wanted))position=pixel;
                    }
                }
            std::cout<<(pattern?"Pattern":"Mirror")<<" / "<<found->name<<": Tree=PASS, View="<<(position?"offered":"MISSING")<<std::endl;
            if(position) {
                QMouseEvent hover(QEvent::MouseMove,*position,QPointF(view->mapToGlobal(position->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&hover);flush();
                for(std::size_t i=0;i<view->selection_candidates_at(*position).size();++i) {
                    if(view->offered_candidate()&&wanted(*view->offered_candidate()))break;
                    click(view,*position,Qt::RightButton);
                }
                check(view->offered_candidate()&&wanted(*view->offered_candidate()),"RMB did not offer the mechanical source");
                static_cast<void>(view->grabFramebuffer());
                check(view->property("gpuSourceWireVertexCount").toInt()>0&&view->property("selectedFeatureFaceTriangleCount").toULongLong()==0,
                    "Mechanical source hover is not authored wire only");
                click(view,*position);
                check(dialog->active_input()==-1&&dialog->derived_copy.source_ids==std::vector<std::string>{id},
                    "View did not confirm the complete mechanical source");
                check(!view->transient_edges().empty(),"Selected mechanical source has no copy preview");
                window.grab().save(QString::fromStdWString((directory/((pattern?"pattern-":"mirror-")+id+".png")).wstring()));
            }else all=false;
            dialog->reject();flush();
            check(view->camera_state()==camera&&window.execute_console_command("documents").data==before&&kernel::body_calculation_count.load()==calls,
                "Source selection/Cancel changed the camera, document or calculated geometry");
        }
        check(all,"Mechanical sources work in Tree but are absent from the View picker");
        std::cout<<"Mechanical Pattern/Mirror Tree and View source selection passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
