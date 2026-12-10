int verify_bend_downstream_material_ui(QApplication& application,
        const std::filesystem::path& directory,const std::filesystem::path& source) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto file=directory/"bend-downstream-ui.prtz";
    std::filesystem::copy_file(source,file,std::filesystem::copy_options::overwrite_existing);
    const auto authored=document::PartDocument::load(file);
    const auto bend=std::ranges::find(authored.history,document::FeatureKind::Bend,&document::HistoryContainer::feature_kind);
    check(bend!=authored.history.end(),"Downstream GUI fixture has no Bend");
    const auto tube=authored.history.back();
    check(tube.feature_kind==document::FeatureKind::Feature,"Downstream GUI fixture has no final ordinary tube");
    const double length=tube.feature.sides[0].length;
    const double allowance=bend->bend.angle_degrees*std::numbers::pi/180*(bend->bend.radius+2*bend->bend.k_factor);
    app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1400,950);window.show();flush();
    check(window.open_document_path(QString::fromStdString(file.string())),"Downstream GUI fixture did not open");flush();
    check(activate_test_body(application,window,authored.body_history.bodies().front().scope.id),"Downstream GUI Body did not activate");
    window.findChild<QAction*>("applicationModeAction2")->trigger();flush();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Downstream GUI View missing");
    const auto dialog=[&]{return dynamic_cast<app::SheetStateDialog*>(window.findChild<QDialog*>("sheetStateDialog"));};
    auto* unbend=window.findChild<QAction*>("unbendAction");
    check(unbend&&unbend->isEnabled(),"Downstream Unbend command unavailable");
    const auto before=window.execute_console_command("documents").data;
    const auto calculations=kernel::body_calculation_count.load();
    unbend->trigger();flush();check(dialog(),"Downstream Unbend dialog missing");
    check(dialog()->available(bend->id)&&!dialog()->available(tube.id),"Rigid tube became an independently unfoldable sheet");
    dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(!dialog()&&window.execute_console_command("documents").data==before&&
        kernel::body_calculation_count.load()==calculations,"Downstream Unbend Cancel calculated or changed the document");
    unbend->trigger();flush();dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!dialog(),"Downstream Unbend OK failed");
    const auto verify_saved=[&](bool flat) {
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        std::vector<kernel::BodyResult> bodies;const auto saved=document::PartDocument::load(file,&bodies);
        check(!bodies.empty()&&bodies.back().calculation_errors.empty(),"Downstream GUI saved unresolved geometry");
        const double expected=3680+184*length+(flat?80*allowance:840*std::numbers::pi);
        check(std::abs(bodies.back().volume-expected)<1e-5,"Downstream GUI saved incorrect material volume");
        check(*saved.find_container(tube.id)==tube,"Downstream GUI rewrote the tube definition");
    };
    verify_saved(true);
    window.findChild<QAction*>("showAxesAction")->setChecked(true);
    view->set_view_direction({1,1,.2});{QEventLoop wait;QTimer::singleShot(950,&wait,&QEventLoop::quit);wait.exec();}
    view->fit_all();flush();
    const auto target=std::ranges::find_if(view->mesh().points,[&](const auto& point) {
        return point.reference.semantic_key.starts_with("profile:path-point:end:from:sheet-state:from:"+tube.id+":centerline:from:origin:");
    });
    check(target!=view->mesh().points.end(),"Current tube axis endpoint missing in GUI");
    const auto endpoint=*target;
    check(std::hypot(endpoint.position.x,endpoint.position.y,endpoint.position.z-allowance-length)<1e-7,"GUI tube endpoint is in the old folded frame");
    const auto before_point=window.execute_console_command("documents").data;
    auto* point_action=window.findChild<QAction*>("featureShortcut0Action");check(point_action&&point_action->isEnabled(),"Point command unavailable");
    const auto point_calculations=kernel::body_calculation_count.load();
    point_action->trigger();flush();
    auto* point_dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));check(point_dialog,"Point properties missing");
    view->set_selection_filter(viewer::SelectionFilter::Points);
    const auto a=view->ray_at({0,0})->first,b=view->ray_at({100,0})->first,c=view->ray_at({0,100})->first;
    const auto u=kernel::dimension_scale(kernel::dimension_sub(b,a),.01),v=kernel::dimension_scale(kernel::dimension_sub(c,a),.01),d=kernel::dimension_sub(endpoint.position,a);
    const auto dot=[](auto p,auto q){return kernel::dimension_dot(p,q);};
    const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
    const QPointF at((dot(d,u)*vv-dot(d,v)*uv)/det,(dot(d,v)*uu-dot(d,u)*uv)/det);
    const auto click=[&](Qt::MouseButton button) {
        for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
        }
    };
    const auto candidates=view->selection_candidates_at(at);
    const auto selected=std::ranges::find_if(candidates,[&](const auto& candidate){return candidate.owner_id==endpoint.reference.owner_id&&candidate.semantic_key==endpoint.reference.semantic_key;});
    check(selected!=candidates.end(),"Current tube endpoint cannot be selected");
    for(auto i=candidates.begin();i!=selected;++i)click(Qt::RightButton);click(Qt::LeftButton);
    const auto pending=point_dialog->pending_value();
    check(std::ranges::any_of(pending.placement.references,[&](const auto& ref){return ref.owner_id==endpoint.reference.owner_id&&ref.semantic_key==endpoint.reference.semantic_key;}),"Tube endpoint click changed its identity");
    check(std::hypot(pending.placement.x,pending.placement.y,pending.placement.z-allowance-length)<1e-7,"Tube endpoint reference uses the folded position");
    point_dialog->reject();flush();
    check(window.execute_console_command("documents").data==before_point&&kernel::body_calculation_count.load()==point_calculations,"Tube endpoint reference/Cancel calculated or changed geometry");
    check(window.grab().save(QString::fromStdString((directory/"bend-downstream-unfolded.png").string())),"Downstream screenshot failed");
    window.findChild<QAction*>("undoAction")->trigger();flush();verify_saved(false);
    window.findChild<QAction*>("redoAction")->trigger();flush();verify_saved(true);
    auto* back=window.findChild<QAction*>("bendBackAction");check(back&&back->isEnabled(),"Downstream Bend Back unavailable");
    back->trigger();flush();check(dialog(),"Downstream Bend Back dialog missing");
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Downstream Bend Back OK failed");verify_saved(false);
    std::cout<<"Downstream tube GUI: actual Unbend/Cancel/OK, current endpoint mouse reference, no-calculation cancellation, Undo/Redo, Bend Back and native save passed\n";
    return 0;
}
