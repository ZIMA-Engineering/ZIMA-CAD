// Compare the screen-relative lengths of the editing axes and datum planes
// with an ordinary Part container in the default Part reference frame.
const auto verify_edit_origin=[&](const document::RenderObject& value) {
    const auto& mesh=view->transient_context_mesh();
    const auto& p=value.placement;
    const auto doc_origin=document::PartDocument{}.origin_viewer_mesh();
    const auto& corners=doc_origin.edges.front().points;
    const auto distance=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
    const auto size=presentation::container_origin_plane_size*view->camera_state()[7]/distance(corners.at(0),corners.at(2));
    const auto owner=value.id+":origin";
    int axes=0,planes=0;
    for(const auto& axis:mesh.axes)if(axis.reference.owner_id==owner) {
        ++axes;
        check(distance(axis.point,kernel::Vec3{p.x,p.y,p.z})<1.e-7&&std::abs(axis.display_length-size*.5)<1.e-7*size,
            "Render Origin axes differ from the Part feature frame");
    }
    for(const auto& edge:mesh.edges)if(edge.reference.owner_id==owner&&edge.reference.semantic_key.starts_with("origin:plane:")) {
        ++planes;
        check(edge.points.size()==5&&std::abs(distance(edge.points.front(),edge.points[1])-size)<1.e-7*size,
            "Render Origin plane differs from the Part feature plane");
    }
    check(axes==3&&planes==3,"Render object is missing its editing Origin");
};
// Exercise the real OpenGL/QPainter output and screen hit test. The model
// inputs are the ordinary Part/Assembly marker generator, including previews.
const auto verify_marker_size=[&](const document::RenderObject& value) {
    viewer::MeshView probe(&window);probe.resize(320,240);probe.show();
    const auto mesh=window.render_object_wire(value);
    probe.set_container_preview_provider([&](const auto&,const auto&){return mesh.edges;},
        [&](const auto& owner,const auto&){return owner==value.id;});
    probe.set_mesh(mesh);probe.set_selection_contract({viewer::CandidateKind::Container});flush();
    const auto& p=value.placement;
    enum class State { Ordinary, Selected, Preview };
    for(auto state:{State::Ordinary,State::Selected,State::Preview}) {
        if(state==State::Selected)probe.confirm_reference(value.id,{},{},viewer::CandidateKind::Container);
        if(state==State::Preview){probe.clear_selection();probe.set_mesh({});probe.set_transient_context_mesh(mesh);flush();}
        for(const auto mode:{viewer::ProjectionMode::Orthographic,viewer::ProjectionMode::Perspective}) {
            QRect baseline;
            for(const double distance:{50.,500.,5000.,50.}) {
                probe.set_camera_frame({p.x+distance,p.y-2*distance,p.z+distance},{-1,2,-1},{0,0,1},mode,distance,45.);
                flush();const auto image=probe.grabFramebuffer();
                QRect bounds;QPoint sample;int pixels=0;
                for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x) {
                    const auto c=image.pixelColor(x,y);
                    const bool ink=state!=State::Ordinary?(c.red()<60&&c.green()>120&&c.blue()>150):
                        (c.red()>150&&c.green()>100&&c.blue()<120&&c.red()>c.green());
                    if(!ink)continue;
                    bounds=bounds.united(QRect(x,y,1,1));sample={x,y};++pixels;
                }
                check(pixels>12&&!bounds.isEmpty(),"Render marker disappeared during zoom");
                if(baseline.isEmpty())baseline=bounds;
                check(std::abs(bounds.width()-baseline.width())<=2&&std::abs(bounds.height()-baseline.height())<=2,
                    "Render marker changed its screen size during zoom");
                if(state==State::Selected)
                    check(probe.property("gpuSourceWireVertexCount").toInt()==0,"Selected Render marker also drew a model-sized wire");
                if(state==State::Ordinary) {
                    const auto candidates=probe.selection_candidates_at(QPointF(sample)/probe.devicePixelRatioF());
                    check(std::ranges::any_of(candidates,[&](const auto& candidate){return candidate.kind==viewer::CandidateKind::Container&&candidate.owner_id==value.id;}),
                        "Screen-sized render marker cannot be picked on its visible stroke");
                    if(distance==500.) {
                        const QPointF at=QPointF(sample)/probe.devicePixelRatioF();
                        QMouseEvent move(QEvent::MouseMove,at,probe.mapToGlobal(at),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(&probe,&move);flush();
                        const auto hover=probe.grabFramebuffer();
                        check(probe.hovered_candidate()&&probe.hovered_candidate()->owner_id==value.id&&
                            probe.property("gpuSourceWireVertexCount").toInt()==0,"Render marker hover must use only the screen symbol");
                        int cyan=0;
                        for(int y=0;y<hover.height();++y)for(int x=0;x<hover.width();++x) {
                            const auto c=hover.pixelColor(x,y);
                            if(c.red()<60&&c.green()>120&&c.blue()>150)++cyan;
                        }
                        check(cyan>12,"Hover did not recolor the Render marker");
                        probe.clear_selection();flush();
                    }
                }
            }
        }
    }
    check(mesh.edges.size()==window.render_object_wire(value).edges.size(),"Marker navigation changed authored input");
    probe.hide();
};
