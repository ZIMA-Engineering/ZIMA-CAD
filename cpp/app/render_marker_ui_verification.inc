// Exercise the real OpenGL/QPainter output and screen hit test. The model
// inputs are the ordinary Part/Assembly marker generator, including previews.
const auto verify_marker_size=[&](const document::RenderObject& value) {
    viewer::MeshView probe(&window);probe.resize(320,240);probe.show();
    const auto mesh=window.render_object_wire(value);
    probe.set_mesh(mesh);probe.set_selection_contract({viewer::CandidateKind::Container});flush();
    const auto& p=value.placement;
    for(bool preview:{false,true}) {
        if(preview){probe.set_mesh({});probe.set_transient_context_mesh(mesh);flush();}
        for(const auto mode:{viewer::ProjectionMode::Orthographic,viewer::ProjectionMode::Perspective}) {
            QRect baseline;
            for(const double distance:{50.,500.,5000.,50.}) {
                probe.set_camera_frame({p.x+distance,p.y-2*distance,p.z+distance},{-1,2,-1},{0,0,1},mode,distance,45.);
                flush();const auto image=probe.grabFramebuffer();
                QRect bounds;QPoint sample;int pixels=0;
                for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x) {
                    const auto c=image.pixelColor(x,y);
                    const bool ink=preview?(c.red()<60&&c.green()>120&&c.blue()>150):
                        (c.red()>150&&c.green()>100&&c.blue()<120&&c.red()>c.green());
                    if(!ink)continue;
                    bounds=bounds.united(QRect(x,y,1,1));sample={x,y};++pixels;
                }
                check(pixels>12&&!bounds.isEmpty(),"Render marker disappeared during zoom");
                if(baseline.isEmpty())baseline=bounds;
                check(std::abs(bounds.width()-baseline.width())<=2&&std::abs(bounds.height()-baseline.height())<=2,
                    "Render marker changed its screen size during zoom");
                if(!preview) {
                    const auto candidates=probe.selection_candidates_at(QPointF(sample)/probe.devicePixelRatioF());
                    check(std::ranges::any_of(candidates,[&](const auto& candidate){return candidate.kind==viewer::CandidateKind::Container&&candidate.owner_id==value.id;}),
                        "Screen-sized render marker cannot be picked on its visible stroke");
                }
            }
        }
    }
    check(mesh.edges.size()==window.render_object_wire(value).edges.size(),"Marker navigation changed authored input");
    probe.hide();
};
