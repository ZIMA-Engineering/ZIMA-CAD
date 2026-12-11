int verify_drawing_circle_edge_ui() {
    using namespace zima;using namespace drawing;
    QTemporaryDir temporary;require(temporary.isValid(),"Circle-edge directory missing");
    const auto directory=std::filesystem::path(temporary.path().toStdWString());
    kernel::OcctKernel kernel;
    auto cylinder=document::PartDocument::create_default(),block=document::PartDocument::create_default();
    cylinder.history={test::circular_feature(cylinder,5,6)};
    block.history={test::rectangular_feature(block,{10,20,6})};
    auto cylinder_result=kernel.evaluate_history(cylinder.kernel_operations()),block_result=kernel.evaluate_history(block.kernel_operations());
    cylinder.save(directory/"cylinder.prtz",cylinder_result);block.save(directory/"block.prtz",block_result);
    auto assembly=assembly::AssemblyDocument::create_default();
    assembly.components.push_back(assembly::AssemblyDocument::create_part_occurrence("Cylinder",cylinder.document_id,directory/"cylinder.prtz",cylinder_result.back()));
    auto edge_part=assembly::AssemblyDocument::create_part_occurrence("Edge",block.document_id,directory/"block.prtz",block_result.back());
    edge_part.placement.x=30;assembly.components.push_back(edge_part);
    assembly.save(directory/"assembly.asmz");
    workspace::Workspace live;live.add_part(cylinder,cylinder_result,directory/"cylinder.prtz");live.add_part(block,block_result,directory/"block.prtz");live.add_assembly(assembly,directory/"assembly.asmz");
    unsigned count{};
    for(int orientation:{0,1,2}) {
    const bool edge_on=orientation==2;
    const double angle=orientation==1?std::numbers::pi/6:0.;
    const double cosine=std::cos(angle),sine=std::sin(angle);
    DrawingView view;view.id="circle-edge-view";view.source_document_id=assembly.document_id;view.source_path=directory/"assembly.asmz";
    view.camera=edge_on?ProjectionCamera{{1,0,0},{0,0,1},{0,-1,0}}:ProjectionCamera{{cosine,0,sine},{0,1,0},{-sine,0,cosine}};view.scale=3;view.x=135;view.y=148;view.show_caption=false;
    workspace::DrawingProjection projection(&live,directory/"circle-edge.drwz");projection.project(view,{.interactive=true});
    const auto rim=std::ranges::find_if(view.measurement_geometry->curves,[](const auto& c){return c.circle&&std::abs(c.circle->center.z-6)<1e-8;});
    const auto line=std::ranges::find_if(view.measurement_geometry->curves,[&](const auto& c){return c.line&&c.points.size()>=2&&(edge_on?(std::abs(c.points.front().y+10)<1e-8&&std::abs(c.points.back().y+10)<1e-8):(std::abs(c.points.front().x-25)<1e-8&&std::abs(c.points.back().x-25)<1e-8))&&std::abs(c.points.front().z-3)<1e-8&&std::abs(c.points.back().z-3)<1e-8;});
    require(rim!=view.measurement_geometry->curves.end()&&line!=view.measurement_geometry->curves.end(),"Cylinder top rim or Assembly edge missing");
    require(!rim->source.instance_path.empty()&&rim->source.instance_path!=line->source.instance_path,"Fixture lost distinct Assembly occurrences");
    const auto rim_reference=rim->source,line_reference=line->source;
    for(bool reverse:{false,true})for(bool center:{false,true})for(int side:{1,-1}) {
        if(center&&side==-1)continue;
        const bool automatic=edge_on&&!center&&side==1;
        auto document=DrawingDocument::create_default();document.sheets.front().views={view};live.add_drawing(document);
        app::DrawingWindow window(&live,false);window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1500,1000);
        window.edit_workspace_document(document.document_id);window.show();flush();
        auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Circle-edge canvas missing");
        const auto screen=[&](Point2 p){const auto box=window.sheet_rectangle_for_test();const double zoom=box.height()/document.sheets.front().height_mm();return QPointF(box.right()-view.x*zoom+p.x*view.scale*zoom,box.bottom()-view.y*zoom-p.y*view.scale*zoom);};
        auto* state=live.open_drawing(document.document_id);const auto revision=state->revision();
        window.findChild<QAction*>("drawingDimensionAction")->trigger();flush();app::DrawingDimensionDialog* pending{};
        for(auto* candidate:window.findChildren<QDialog*>())if(auto* d=dynamic_cast<app::DrawingDimensionDialog*>(candidate);d&&d->isVisible())pending=d;
        require(pending,"Circle-edge Properties missing");
        pending->findChild<QComboBox*>("drawingDimensionType")->setCurrentIndex(automatic?5:int(DrawingDimensionKind::Linear));flush();
        for(int i=0;i<2;++i) {
            const bool circle=(i==0)!=reverse;
            const auto reference=circle?rim_reference:line_reference;
            const auto kind=circle?(center?DimensionAttachmentKind::Center:edge_on?DimensionAttachmentKind::Line:DimensionAttachmentKind::Tangent):DimensionAttachmentKind::Line;
            auto* mode=pending->findChild<QComboBox*>(QString("dimensionAttachmentMode%1").arg(i));require(mode,"Circle-edge input mode missing");
            if(!automatic){const int index=mode->findData(int(kind));require(index>=0,"Circle-edge input mode unavailable");mode->setCurrentIndex(index);flush();}
            const Point2 contact=edge_on?(circle?Point2{center?0.:3.,6}:Point2{30,3}):circle?(center?Point2{6*sine,0}:Point2{3*cosine+6*sine,4}):Point2{25*cosine+3*sine,2};const auto point=screen(contact);
            mouse(canvas,QEvent::MouseMove,point,Qt::NoButton,Qt::NoButton);
            const double scale=view.scale*window.sheet_rectangle_for_test().height()/document.sheets.front().height_mm();
            auto candidates=measurement_candidates(view,contact,8/scale,pending->pick_request());
            for(auto& c:candidates)c.distance*=scale;std::stable_sort(candidates.begin(),candidates.end(),measurement_candidate_precedes);
            const auto target=std::ranges::find_if(candidates,[&](const auto& c){return c.attachment.reference==reference&&c.attachment.kind==kind&&(edge_on||!circle||center||c.attachment.side==side);});
            require(target!=candidates.end(),"Canvas did not offer the exact circle/edge attachment");
            for(auto it=candidates.begin();it!=target;++it){mouse(canvas,QEvent::MouseButtonPress,point,Qt::RightButton,Qt::RightButton);mouse(canvas,QEvent::MouseButtonRelease,point,Qt::RightButton,Qt::NoButton);QContextMenuEvent menu(QContextMenuEvent::Mouse,point.toPoint(),canvas->mapToGlobal(point.toPoint()));QApplication::sendEvent(canvas,&menu);flush();}
            mouse(canvas,QEvent::MouseButtonPress,point,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,point,Qt::LeftButton,Qt::NoButton);
            require(pending->value().attachments.at(i).reference==reference,"Circle-edge mouse selected another occurrence");
        }
        require(pending->placing()&&pending->value().kind==DrawingDimensionKind::Linear,"Circle-edge pair became a non-linear dimension");
        pick(canvas,screen(edge_on?Point2{-12,4.5}:Point2{15*cosine+3*sine,18}));
        auto* ok=pending->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);require(ok->isEnabled(),"Circle-edge dimension cannot commit");ok->click();flush();
        const auto created=state->document().sheets.front().dimensions;require(created.size()==1&&state->revision()==revision+1,"Circle-edge creation history differs");
        const auto check=[&](const DrawingDocument& doc){const auto result=evaluate_drawing_dimension(*doc.find_view(view.id),doc.sheets.front().dimensions.front());require(result.state==MeasurementState::Resolved&&result.presentations.size()==1,"Circle-edge dimension is unresolved");const auto& p=result.presentations.front();const double expected=edge_on?3.:25*cosine-3*sine-(center?0.:side*5*cosine);require(p.kind==kernel::ViewerDimensionKind::Linear&&std::abs(p.value-expected)<1e-8&&(edge_on?std::abs(p.line_first.x-p.line_second.x):std::abs(p.line_first.y-p.line_second.y))<1e-8,"Circle-edge linear value or geometry is incorrect");};
        check(state->document());
        require(state->undo()&&state->document().sheets.front().dimensions.empty()&&state->redo()&&state->document().sheets.front().dimensions==created,"Circle-edge Undo/Redo lost references");
        window.edit_workspace_document(document.document_id);flush();
        for(const QPointF delta:{QPointF(10,-15),QPointF(-20,25)}){const auto grip=window.annotation_handle_for_test(created.front().id,0,true);require(grip.has_value(),"Circle-edge text grip missing");pick(canvas,*grip);mouse(canvas,QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);mouse(canvas,QEvent::MouseMove,*grip+delta,Qt::NoButton,Qt::LeftButton);mouse(canvas,QEvent::MouseButtonRelease,*grip+delta,Qt::LeftButton,Qt::NoButton);check(state->document());}
        const auto saved=directory/("circle-edge-"+std::to_string(count)+".drwz");state->document().save(saved);check(DrawingDocument::load(saved));
        canvas->grab().save(QString("build/circle-edge-%1.png").arg(count++));
    }
    }
    require(live.open_part(cylinder.document_id)->session.revision()==0&&live.open_part(block.document_id)->session.revision()==0,"Dimension changed source Parts");
    std::cout<<"Cylinder top circle/Assembly edge: eighteen GUI pairs, top/oblique/90-degree vertical views, automatic and explicit linear types, centers and applicable tangent sides, both orders, linear equations, drags, Undo/Redo and reopen passed\n";
    return 0;
}
