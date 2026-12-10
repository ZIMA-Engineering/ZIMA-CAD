// Included inside verify_assembly_modes_ui: exercise the same private GUI
// command callbacks while retaining the ordinary displayed Assembly.
{
    auto* view=window.viewer_;
    const auto revision=window.workspace_.open_assembly(nested.document_id)->session.revision();
    const auto parent_revision=window.workspace_.open_assembly(top.document_id)->session.revision();
    const auto original_sections=document::serialize_sections(window.workspace_.open_assembly(nested.document_id)->session.document().sections);
    const auto editor=[&]() {return dynamic_cast<SectionPropertiesDialog*>(window.section_dialog_.data());};
    const auto section_row=[&]() {
        auto* group=row("document-sections",outer_path);check(group,"Nested Sections disappeared");
        group->setExpanded(true);flush();check(group->childCount()==2,"Nested Sections lost their contents");
        return group->child(1);
    };
    const auto passive_geometry=[&] {
        std::vector<std::array<double,3>> vertices;
        const auto& mesh=view->mesh();
        for(std::size_t i=0;i<mesh.triangle_references.size();++i)
            if(mesh.triangle_references[i].instance_path.starts_with(repeated_path))
                for(unsigned j=0;j<3;++j) {
                    const auto& p=mesh.vertices.at(mesh.triangles.at(3*i+j));vertices.push_back({p.x,p.y,p.z});
                }
        return vertices;
    };
    const auto passive=passive_geometry();check(!passive.empty(),"Repeated passive component has no material");
    const auto full_triangle_count=view->mesh().triangles.size();
    auto* create=window.findChild<QAction*>("createSectionAction");
    check(create&&create->isEnabled(),"Active subassembly cannot create a Section");
    create->trigger();flush();check(editor()&&editor()->isVisible(),"Nested Section creation did not open Properties");
    check(window.section_document_id_==nested.document_id&&window.properties_dialog_instance_path_==outer_path,
        "Section creation lost its exact owning occurrence");
    editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(!editor()&&window.workspace_.open_assembly(nested.document_id)->session.revision()==revision,
        "Cancel inserted a Section or changed source history");
    check(create->isEnabled(),"Closing nested Section Properties disabled creation");
    window.show_tree_item_properties(section_row());flush();check(editor(),"Cannot edit nested Section");
    editor()->findChild<QCheckBox*>("sectionShowPlane")->setChecked(true);flush();
    const auto line_is_placed=[&] {
        bool first=false,last=false;
        for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==section.id&&edge.reference.instance_path==outer_path)
            for(const auto& p:edge.points) {
                first|=std::abs(p.x-92.5)<1e-8&&std::abs(p.y-25)<1e-8&&std::abs(p.z-12)<1e-8;
                last|=std::abs(p.x-92.5)<1e-8&&std::abs(p.y-55)<1e-8&&std::abs(p.z-12)<1e-8;
            }
        return first&&last;
    };
    check(line_is_placed()&&passive_geometry()==passive,"Nested Section preview lost its transformed frame or changed passive material");
    // Both endpoints are mapped independently from the authored local frame:
    // placement (100,30,12), Rz=90 => (100-y,30+x,12+z).
    editor()->findChild<QPushButton*>("editSectionSketch")->click();flush();
    check(window.sweep_profile_sketch_draft_&&!window.active_sketch_id_.empty(),"Nested Section did not enter its owned Sketch");
    {QEventLoop animation;QTimer::singleShot(1000,&animation,&QEventLoop::quit);animation.exec();}
    const auto sketch_id=section.sketch.id;
    const auto point_id=section.sketch.segments.front().second_point_id;
    auto* selection=window.findChild<QAction*>("sketchSelectAction");
    if(selection)selection->trigger();
    const auto point_in_draft=[&] {
        const auto& points=window.sweep_profile_sketch_draft_->points;
        const auto p=std::ranges::find(points,point_id,&sketcher::SketchPoint::id);
        check(p!=points.end(),"Section drag changed its native point identity");return *p;
    };
    const auto project=[&](const sketcher::SketchPoint& point) {
        const QPointF middle(view->width()/2.,view->height()/2.);
        const auto local=[&](QPointF pixel) {
            const auto ray=view->ray_at(pixel);check(ray.has_value(),"Missing nested Sketch ray");
            const double t=(12-ray->first.z)/ray->second.z;
            const double x=ray->first.x+t*ray->second.x,y=ray->first.y+t*ray->second.y;
            return std::array<double,2>{y-30,100-x};
        };
        const auto c=local(middle),x=local(middle+QPointF(100,0)),y=local(middle+QPointF(0,100));
        const double a=x[0]-c[0],b=y[0]-c[0],d=x[1]-c[1],e=y[1]-c[1],det=a*e-b*d;
        check(std::abs(det)>1e-8,"Nested Sketch is not facing the camera");
        return middle+QPointF(100*((point.x-c[0])*e-(point.y-c[1])*b)/det,
            100*((point.y-c[1])*a-(point.x-c[0])*d)/det);
    };
    const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons) {
        QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(view,&event);flush();
    };
    for(unsigned attempt=0;attempt<3;++attempt) {
        const auto before=point_in_draft();const auto start=project(before),finish=start+QPointF(24+attempt*3,11);
        check(std::ranges::any_of(view->selection_candidates_at(start),[&](const auto& candidate) {
            return candidate.owner_id==sketch_id&&candidate.semantic_key=="point:"+point_id&&candidate.instance_path==outer_path;
        }),"Nested Section endpoint is not offered in its exact occurrence");
        mouse(QEvent::MouseMove,start,Qt::NoButton,Qt::NoButton);
        mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,finish,Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,finish,Qt::LeftButton,Qt::NoButton);
        const auto after=point_in_draft();check(std::hypot(after.x-before.x,after.y-before.y)>1e-5,"Nested Section point did not move");
        bool exact=false;
        for(const auto& point:view->mesh().points)if(point.reference.owner_id==sketch_id&&point.reference.semantic_key=="point:"+point_id&&point.reference.instance_path==outer_path)
            exact=std::abs(point.position.x-(100-after.y))<1e-8&&std::abs(point.position.y-(30+after.x))<1e-8&&std::abs(point.position.z-12)<1e-8;
        check(exact&&passive_geometry()==passive,"Nested Sketch drag used the wrong frame or changed passive material");
        window.findChild<QAction*>("undoAction")->trigger();flush();check(point_in_draft()==before,"Nested Sketch Undo changed the wrong document");
        window.findChild<QAction*>("redoAction")->trigger();flush();check(point_in_draft()==after,"Nested Sketch Redo lost the moved point");
    }
    window.findChild<QAction*>("finishSketchAction")->trigger();flush();check(editor()&&editor()->isVisible(),"Finishing nested Sketch did not return to Properties");
    editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(document::serialize_sections(window.workspace_.open_assembly(nested.document_id)->session.document().sections)==original_sections&&
        window.workspace_.open_assembly(nested.document_id)->session.revision()==revision,"Cancel committed the nested Sketch draft");
    // The local equations must also survive numeric entry through the placed
    // dimension overlay. Exercise signed projections and both endpoint orders.
    if(std::string_view(language)=="cs")for(const auto kind:{sketcher::DimensionKind::Distance,
            sketcher::DimensionKind::DistanceX,sketcher::DimensionKind::DistanceY,sketcher::DimensionKind::Angle})
        for(const bool reverse:{false,true}) {
            window.show_tree_item_properties(section_row());flush();check(editor(),"Cannot open nested dimension fixture");
            auto draft=section.sketch;draft.points.back().y=11.5;
            if(reverse)std::swap(draft.segments.front().first_point_id,draft.segments.front().second_point_id);
            draft.apply_dimension(draft.create_segment_dimension(draft.segments.front().id,kind));
            // Projected point-pair dimensions display a magnitude while their
            // signed local difference retains the selected endpoint order.
            const auto dimension=draft.dimensions.front();
            editor()->set_sketch(0,draft);flush();
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=draft.id;candidate.semantic_key="dimension:"+dimension.id;candidate.instance_path=outer_path;
            for(const double increment:{1.,-2.,3.}) {
                const bool projection=kind==sketcher::DimensionKind::DistanceX||kind==sketcher::DimensionKind::DistanceY;
                const double target=(projection?std::abs(dimension.value):dimension.value)+increment;
                const double signed_target=projection?std::copysign(target,dimension.value):target;
                window.edit_dimension_inline(candidate);flush();
                auto* field=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
                check(field&&field->isVisible(),"Nested Section dimension cannot be edited in its occurrence");
                field->setText(QString::number(target,'g',15));QMetaObject::invokeMethod(field,"returnPressed");flush();
                const auto actual=editor()->values().sketch;
                const auto* a=actual.find_point(dimension.first_point_id);const auto* b=actual.find_point(dimension.second_point_id);
                check(a&&b,"Nested dimension edit lost point identity");
                const double dx=b->x-a->x,dy=b->y-a->y;
                const double measured=kind==sketcher::DimensionKind::DistanceX?dx:
                    kind==sketcher::DimensionKind::DistanceY?dy:kind==sketcher::DimensionKind::Angle?
                    std::atan2(dy,dx)*180./3.14159265358979323846:std::hypot(dx,dy);
                const double error=kind==sketcher::DimensionKind::Angle?std::remainder(measured-signed_target,360.):measured-signed_target;
                if(std::abs(error)>=1e-7||passive_geometry()!=passive)
                    std::cerr<<"Nested dimension kind="<<int(kind)<<" reverse="<<reverse<<" target="<<target
                        <<" measured="<<measured<<" value="<<actual.dimensions.front().value
                        <<" side="<<actual.dimensions.front().solution_side<<" passive="<<(passive_geometry()==passive)<<std::endl;
                check(std::abs(error)<1e-7&&passive_geometry()==passive,"Nested dimension edit violates its local equation or changes passive material");
                check(window.workspace_.open_assembly(nested.document_id)->session.revision()==revision,
                    "Numeric Section preview committed source history");
            }
            editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(document::serialize_sections(window.workspace_.open_assembly(nested.document_id)->session.document().sections)==original_sections,
                "Cancel retained a nested numeric dimension edit");
        }
    window.show_tree_item_properties(section_row());flush();check(editor(),"Cannot reopen nested Section");
    editor()->findChild<QCheckBox*>("sectionShowPlane")->setChecked(true);
    editor()->findChild<QCheckBox*>("sectionShowCut")->setChecked(true);
    editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Nested Section OK failed");
    check(line_is_placed()&&passive_geometry()==passive,"Active nested cut changed the repeated passive occurrence");
    double low=1e100,high=-1e100;
    const auto& clipped=view->mesh();
    for(std::size_t i=0;i<clipped.triangle_references.size();++i)if(clipped.triangle_references[i].instance_path==inner_path)
        for(unsigned j=0;j<3;++j) {const auto x=clipped.vertices.at(clipped.triangles.at(3*i+j)).x;low=std::min(low,x);high=std::max(high,x);}
    check(std::abs(high-low-7.5)<1e-7&&(std::abs(low-92.5)<1e-7||std::abs(high-92.5)<1e-7),
        "Nested cut does not match the independent half-box plane equation");
    const auto changed=document::serialize_sections(window.workspace_.open_assembly(nested.document_id)->session.document().sections);
    check(window.workspace_.open_assembly(top.document_id)->session.revision()==parent_revision&&kernel::body_calculation_count.load()==calls,
        "Section editing modified parent history or recalculated material");
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
    check(document::serialize_sections(assembly::AssemblyDocument::load(nested_path).sections)==changed,"Nested Section did not save to its own source");
    window.findChild<QAction*>("undoAction")->trigger();flush();
    check(document::serialize_sections(window.workspace_.open_assembly(nested.document_id)->session.document().sections)==original_sections,"Nested Section OK did not undo");
    check(view->mesh().triangles.size()==full_triangle_count&&create->isEnabled(),"Section Undo failed to restore full material and command availability");
    window.findChild<QAction*>("redoAction")->trigger();flush();
    check(document::serialize_sections(window.workspace_.open_assembly(nested.document_id)->session.document().sections)==changed,"Nested Section OK did not redo");
    check(create->isEnabled(),"Nested Section Redo disabled creation");
    check(section_row()->background(0).color()==QColor("#4DD811"),"Valid active Section lost its green Tree state after reference validation");
    for(const auto& path:{outer_path,repeated_path}) {
        auto* group=row("document-sections",path);
        for(auto* p=group;p;p=p->parent())p->setExpanded(true);
    }
    view->set_standard_view(viewer::StandardView::Isometric);view->fit_points(view->mesh().vertices);
    {QEventLoop animation;QTimer::singleShot(1000,&animation,&QEventLoop::quit);animation.exec();}
    flush();
    check(window.grab().save(QString::fromStdWString((directory/(std::string("nested-section-")+language+".png")).wstring())),"Nested Section capture failed");
    // Restore the fixture's original presentation for the remaining mode tests.
    window.findChild<QAction*>("undoAction")->trigger();flush();
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
}
