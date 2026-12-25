static void verify_centerline_arc_placement_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto sketch=sketcher::Sketch::create_default();
    const auto arc=sketcher::add_three_point_arc(sketch,{-30,10},{40,10},{5,40});
    sketch.set_geometry_centerline(arc.arc_id,true);sketch.set_geometry_visible_in_3d(arc.arc_id,true);
    auto part=test::mechanism::part(sketch);sketch=part.sketches.front();
    const auto path=directory/"centerline-arc-placement.prtz";part.save(path);
    app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
    window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1800,1000);window.show();flush();
    check(window.open_document_path(QString::fromStdString(path.string())),"Centerline Arc fixture open failed");flush();
    check(activate_test_body(application,window,part.body_owner_for_object(sketch.owner_container_id)->scope.id),"Centerline Arc Body activation failed");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Centerline Arc View missing");
    auto* filter=window.findChild<QComboBox*>("selectionFilterCombo");
    auto* views=window.findChild<QComboBox*>("standardViewCombo");
    check(filter&&views,"View toolbar choices missing");
    for(auto* combo:{filter,views})for(int i=0;i<combo->count();++i)
        check(!combo->itemIcon(i).isNull(),"A View toolbar choice has no icon");
    view->set_view_direction({0,0,-1});view->fit_points({{-50,-35,0},{60,60,0}});flush();
    QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();
    const auto screen=[&](const kernel::Vec3& p) {
        const auto local=[&](QPointF at){const auto ray=view->ray_at(at);check(ray.has_value(),"Centerline Arc ray missing");return *sketch.intersect_ray(ray->first,ray->second);};
        const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
        const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
        const auto q=sketch.local_point(p);
        return QPointF(((q[0]-a[0])*vy-(q[1]-a[1])*vx)/det,(ux*(q[1]-a[1])-uy*(q[0]-a[0]))/det);
    };
    const auto mouse=[&](QPointF at,QEvent::Type type,Qt::MouseButton button) {
        QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(view,&event);flush();
    };
    const auto& source_arc=sketch.arcs.front();
    const std::array ids{source_arc.center_point_id,arc.start_point_id,arc.end_point_id,arc.through_point_id};
    for(const auto& id:ids)check(std::ranges::any_of(view->mesh().points,[&](const auto& p) {
        return p.reference.owner_id==sketch.id&&p.reference.semantic_key=="point:"+id&&p.construction;
    }),"Inactive Part discarded an Arc center/endpoint/through-point reference");
    const auto native_before=document::PartDocument::load(path);
    const bool undo_before=window.findChild<QAction*>("undoAction")->isEnabled();
    for(int category:{0,2})for(const auto& id:ids) {
        auto* create=window.findChild<QAction*>("extrusionAction");check(create&&create->isEnabled(),"Feature creation unavailable");create->trigger();flush();
        app::PrimitivePropertiesDialog* dialog{};
        for(auto* candidate:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(candidate);p&&p->isVisible())dialog=p;
        check(dialog,"Feature Properties missing");
        auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
        check(table&&table->item(0,1),"Feature placement input missing");
        const auto input=QPointF(table->visualItemRect(table->item(0,1)).center());
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,input,QPointF(table->viewport()->mapToGlobal(input.toPoint())),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(table->viewport(),&event);flush();
        }
        filter->setCurrentIndex(category);flush();
        const auto* source=sketch.find_point(id);const auto at=screen(sketch.world_point(source->x,source->y));
        const auto wanted=[&](const auto& c){return c.kind==viewer::CandidateKind::SketchPoint&&c.owner_id==sketch.id&&c.semantic_key=="point:"+id;};
        mouse(at,QEvent::MouseMove,Qt::NoButton);
        const auto candidates=view->selection_candidates_at(at);
        check(std::ranges::any_of(candidates,wanted),"Feature reference entry does not offer a centerline Arc point");
        for(std::size_t n=0;n<candidates.size()&&(!view->offered_candidate()||!wanted(*view->offered_candidate()));++n) {
            mouse(at,QEvent::MouseButtonPress,Qt::RightButton);mouse(at,QEvent::MouseButtonRelease,Qt::RightButton);
        }
        check(view->offered_candidate()&&wanted(*view->offered_candidate()),"Arc point cannot be reached through the reference cycle");
        const auto calculations=kernel::body_calculation_count.load();
        mouse(at,QEvent::MouseButtonPress,Qt::LeftButton);mouse(at,QEvent::MouseButtonRelease,Qt::LeftButton);
        const auto refs=dialog->references_without(4);
        check(refs.size()==1&&refs.front().owner_id==sketch.id&&refs.front().semantic_key=="point:"+id,
            "Arc point click did not populate the exact placement reference");
        const auto placed=dialog->placement_seed();
        check(std::hypot(placed.x-source->x,placed.y-source->y,placed.z)<1e-8,"Arc point placement lost exact coordinates");
        check(kernel::body_calculation_count.load()==calculations,"Arc point entry calculated material");
        dialog->reject();flush();
        check(window.findChild<QAction*>("undoAction")->isEnabled()==undo_before,"Cancelled Arc placement created an Undo entry");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto saved=document::PartDocument::load(path);
        check(saved.history==native_before.history&&saved.sketches.size()==native_before.sketches.size()&&
            std::equal(saved.sketches.begin(),saved.sketches.end(),native_before.sketches.begin(),
                [](const auto& a,const auto& b){return a.serialized()==b.serialized();}),
            "Cancelling Arc point placement modified the source document");
    }
    filter->setCurrentIndex(0);flush();
    window.grab().save(QString::fromStdString((directory/"centerline-arc-idle.png").string()));
    std::cout<<"Centerline Arc: exact center, both endpoints and through point in Part View and actual All/Points placement entry, reference identity, Cancel and zero material calculations passed\n";
}

static int verify_three_point_arc_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        for(int side:{-1,1}) {
            auto sketch=sketcher::Sketch::create_default();
            static_cast<void>(sketch.add_point(-30,-30));static_cast<void>(sketch.add_point(90,90));
            const auto rail=sketch.add_segment(65,10,65,70);
            auto part=test::mechanism::part(sketch);sketch=part.sketches.front();
            const auto path=directory/("three-point-arc-"+std::to_string(side)+".prtz");part.save(path);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1400,950);window.show();flush();
            check(window.open_document_path(QString::fromStdString(path.string())),"Three-point fixture open failed");flush();
            check(activate_test_body(application,window,part.body_owner_for_object(sketch.owner_container_id)->scope.id),"Arc Body activation failed");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch")row=*i;
            check(row,"Arc Sketch row missing");window.show_tree_item_properties(row);flush();
            window.findChild<QPushButton*>("sketchOpenButton")->click();flush();
            QEventLoop settle;QTimer::singleShot(1000,&settle,&QEventLoop::quit);settle.exec();flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Arc View missing");
            const auto live=[&]() -> const sketcher::Sketch& {return *window.active_sketch_for_test();};
            const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Arc cursor ray unavailable");return *live().intersect_ray(ray->first,ray->second);};
            const auto screen=[&](std::array<double,2> p) {
                const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
                const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
                return QPointF(((p[0]-a[0])*vy-(p[1]-a[1])*vx)/det,(ux*(p[1]-a[1])-uy*(p[0]-a[0]))/det);
            };
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton) {
                QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
            };
            const auto click=[&](std::array<double,2> p) {const auto at=screen(p);mouse(at,QEvent::MouseMove,Qt::NoButton);mouse(at,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(at,QEvent::MouseButtonRelease,Qt::LeftButton);};
            auto* command=window.findChild<QAction*>("sketchThreePointArcAction");check(command&&command->isEnabled(),"Three-point action unavailable");
            using Kind=sketcher::ConstraintKind;
            const auto validate_chord=[&](Kind kind) {
                const auto& s=live();
                check(s.arcs.size()==1,"Missing test arc");
                const auto& arc=s.arcs.front();
                const auto* a=s.find_point(arc.start_point_id);const auto* b=s.find_point(arc.end_point_id);
                check(a&&b&&std::ranges::count(s.constraints,kind,&sketcher::SketchConstraint::kind)==1,"Chord constraint missing or duplicated");
                check(kind==Kind::Vertical?std::abs(a->x-b->x)<1.e-6:std::abs(a->y-b->y)<1.e-6,"Arc chord equation failed");
                if(kind==Kind::Symmetric)check(std::abs(a->x+b->x)<1.e-6&&
                    std::ranges::count(s.constraints,Kind::Horizontal,&sketcher::SketchConstraint::kind)==0,"Symmetric chord overconstrained");
            };
            const auto before=live().serialized();const auto calculations=kernel::body_calculation_count.load();
            for(const auto kind:{Kind::Horizontal,Kind::Vertical,Kind::Symmetric}) {
                command->trigger();flush();
                if(kind==Kind::Horizontal){click({10,26});click({65,26.08});click({37,26+side*12.});}
                if(kind==Kind::Vertical){click({28,10});click({28.08,60});click({28+side*16.,35});}
                if(kind==Kind::Symmetric){click({-12,47});click({12.08,47.08});click({3,47+side*9.});}
                validate_chord(kind);
                if(kind==Kind::Horizontal)check(std::ranges::any_of(live().constraints,[&](const auto& c){
                    return c.kind==Kind::PointOnLine&&c.geometry_id==rail&&std::abs(live().find_point(c.first_point_id)->x-65.)<1.e-6;
                }),"Chord inference lost line contact");
                window.findChild<QAction*>("viewSelectionAction")->trigger();flush();
                window.findChild<QAction*>("undoAction")->trigger();flush();check(live().serialized()==before,"Chord Undo failed");
                window.findChild<QAction*>("redoAction")->trigger();flush();validate_chord(kind);
                window.findChild<QAction*>("undoAction")->trigger();flush();
            }
            command->trigger();flush();
            click({10,12});click({50,12});click({30,12});
            check(live().serialized()==before,"Collinear third click committed a document change");
            mouse(screen({30,12+side*28.}),QEvent::MouseMove,Qt::NoButton);
            check(!view->transient_edges().empty()&&view->transient_edges().front().points.size()>20,"Three-point arc has no curved live preview");
            click({30,12+side*28.});check(live().arcs.size()==1,"Three clicks did not create an ordinary arc");
            validate_chord(Kind::Horizontal);
            const auto contact=std::ranges::find(live().constraints,sketcher::ConstraintKind::PointOnCircle,&sketcher::SketchConstraint::kind);
            check(contact!=live().constraints.end(),"Three-point arc lost its editable through point");const auto through=contact->first_point_id;
            const auto accepted=live().serialized();window.findChild<QAction*>("undoAction")->trigger();flush();check(live().serialized()==before,"Arc creation Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(live().serialized()==accepted,"Arc creation Redo failed");
            window.findChild<QAction*>("viewSelectionAction")->trigger();flush();
            for(double delta:{2.,-3.,1.}) {
                const auto old=*live().find_point(through);const auto a=screen({old.x,old.y}),b=screen({old.x+delta,old.y+delta});const auto original=live().serialized();
                mouse(a,QEvent::MouseMove,Qt::NoButton);mouse(a,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
                mouse(b,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(b,QEvent::MouseButtonRelease,Qt::LeftButton);
                check(live().serialized()!=original,"Mouse drag did not move the three-point arc contact");
                validate_chord(Kind::Horizontal);
                const auto arc=live().arcs.front();const auto* c=live().find_point(arc.center_point_id);const auto* p=live().find_point(through);
                check(std::abs(std::hypot(p->x-c->x,p->y-c->y)-arc.radius)<1e-6,"GUI drag broke circle incidence");
                const auto moved=live().serialized();window.findChild<QAction*>("undoAction")->trigger();flush();check(live().serialized()==original,"Arc drag Undo failed");
                window.findChild<QAction*>("redoAction")->trigger();flush();check(live().serialized()==moved,"Arc drag Redo failed");
            }
            auto* dimension_action=window.findChild<QAction*>("sketchUniversalDimensionAction");
            check(dimension_action&&dimension_action->isEnabled(),"Arc dimension command unavailable");
            const auto arc=live().arcs.front();const auto* center=live().find_point(arc.center_point_id);
            const double pick_angle=arc.start_angle+.28*(arc.end_angle-arc.start_angle);
            dimension_action->trigger();flush();
            click({center->x+arc.radius*std::cos(pick_angle),center->y+arc.radius*std::sin(pick_angle)});
            click({80,70});
            if(auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");editor&&editor->isVisible()) {
                QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
            }
            check(live().dimensions.size()==1&&live().dimensions.front().kind==sketcher::DimensionKind::Radius,
                "Three-point arc cannot be dimensioned through ordinary mouse entry");
            const auto size_id=live().dimensions.front().id;
            window.findChild<QAction*>("viewSelectionAction")->trigger();flush();
            for(double factor:{1.08,.94,1.03}) {
                const auto shown=std::ranges::find(view->mesh().dimensions,"dimension:"+size_id,
                    [](const auto& value){return value.reference.semantic_key;});
                check(shown!=view->mesh().dimensions.end(),"Arc dimension presentation missing");
                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
                candidate.owner_id=sketch.id;candidate.semantic_key="dimension:"+size_id;
                candidate.geometry_index=std::size_t(shown-view->mesh().dimensions.begin());
                const auto label=view->candidate_dimension_label_position(candidate);check(label.has_value(),"Arc dimension label missing");
                mouse(*label,QEvent::MouseMove,Qt::NoButton);
                mouse(*label,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
                mouse(*label,QEvent::MouseButtonRelease,Qt::LeftButton);
                auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
                check(editor&&editor->isVisible(),"Three-point arc dimension value editor missing");
                editor->setText(QString::number(arc.radius*factor,'g',15));
                QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
                const auto current=live().arcs.front();const auto* c=live().find_point(current.center_point_id);
                check(std::abs(current.radius-arc.radius*factor)<1e-6,"GUI dimension edit lost requested arc radius");
                validate_chord(Kind::Horizontal);
                for(const auto& id:{current.start_point_id,current.end_point_id,through}) {
                    const auto* point=live().find_point(id);
                    check(std::abs(std::hypot(point->x-c->x,point->y-c->y)-current.radius)<1e-6,
                        "GUI dimension edit broke arc incidence");
                }
                const auto edited=live().serialized();window.findChild<QAction*>("undoAction")->trigger();flush();
                window.findChild<QAction*>("redoAction")->trigger();flush();check(live().serialized()==edited,"Arc dimension edit Undo/Redo failed");
            }
            command->trigger();flush();const auto unchanged=live().serialized();click({-10,15});
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
            check(live().serialized()==unchanged,"Escape committed an unfinished three-point arc");
            check(kernel::body_calculation_count.load()==calculations,"Sketch arc interaction invoked OCCT");
            window.grab().save(QString::fromStdString((directory/("three-point-arc-"+std::to_string(side)+".png")).string()));
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            app::SketchPropertiesDialog* properties{};for(auto* d:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::SketchPropertiesDialog*>(d);p&&p->isVisible())properties=p;
            check(properties,"Arc did not return to Sketch Properties");const auto result=properties->pending_value().first;
            properties->buttons()->button(QDialogButtonBox::Ok)->click();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=document::PartDocument::load(path);check(saved.sketches.front().arcs==result.arcs&&saved.sketches.front().constraints==result.constraints,"Arc save/reopen lost native contacts");
        }
        verify_centerline_arc_placement_ui(application,directory);
        std::cout<<"Three-point arc GUI: H/V/S, line contact, both sides, actual mouse creation/preview, collinear rejection, point dragging, radius entry and repeated value edits, Escape, Undo/Redo, native reopen and zero OCCT passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
