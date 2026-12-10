// Included in the cantilever GUI matrix after the standalone result checks.
// Reuse the same solved source in a nested occurrence and a passive sibling.
{
    const auto local_deformation=*window.active_fem_deformation();
    window.fem_show_extrema_=true;window.update_fem_result_markers();
    const auto local_markers=view->result_markers();
    check(local_markers.size()>=2,"Standalone FEM extrema oracle is missing");
    window.fem_show_extrema_=false;
    auto sub=assembly::AssemblyDocument::create_default();
    const auto sub_file=directory/"fem-result-sub.asmz";
    window.workspace_.add_assembly(sub,sub_file);
    const auto inner=window.workspace_.insert_open_part(sub.document_id,beam.document_id,"Analyzed beam");
    sub=window.workspace_.open_assembly(sub.document_id)->session.document();
    sub.find_occurrence(inner)->placement={40,20,10,0,0,90};
    window.workspace_.open_assembly(sub.document_id)->session.commit(sub);sub.save(sub_file);
    auto top=assembly::AssemblyDocument::create_default();
    const auto top_file=directory/"fem-result-top.asmz";
    window.workspace_.add_assembly(top,top_file);
    const auto outer=window.workspace_.insert_open_assembly(top.document_id,sub.document_id,"Rotated group");
    const auto peer=window.workspace_.insert_open_part(top.document_id,beam.document_id,"Passive beam");
    top=window.workspace_.open_assembly(top.document_id)->session.document();
    top.find_occurrence(outer)->placement={100,-30,20,90,0,0};
    top.find_occurrence(peer)->placement={-70,0,0,0,0,0};
    window.workspace_.open_assembly(top.document_id)->session.commit(top);top.save(top_file);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(top_file))),
        "Cannot display the nested FEM assembly");flush();
    const assembly::InstancePath occurrence{{outer,inner}};
    check(window.activate_occurrence_for_test(occurrence.encoded()),"Cannot activate the nested FEM Part");flush();
    window.activate_body(beam_fem);flush();
    check(window.active_fem_body()&&window.active_fem_deformation(),"Nested activation lost the cached FEM result");
    const auto calls=kernel::body_calculation_count.load();
    const auto result_revision=window.workspace_.open_part(beam.document_id)->session.revision();
    window.show_fem_deformation_=true;window.preserve_view_on_refresh_=true;window.refresh_scene();flush();
    const auto range=view->result_mesh_range();
    check(range.triangle_count==local_deformation.triangles.size()/3&&range.vertex_count==local_deformation.vertices.size()&&
        range.first_triangle>0&&range.first_vertex>0&&view->triangle_scalar_field()==colors,
        "Nested FEM field did not retain its isolated result range");
    for(std::size_t i=range.first_triangle;i<range.first_triangle+range.triangle_count;++i) {
        const auto& face=view->mesh().triangle_references.at(i);
        check(!face.valid()&&face.instance_path==occurrence.encoded(),
            "Nested FEM triangle became an authored CAD reference or lost its occurrence");
    }
    for(std::size_t i=0;i<range.vertex_count;++i) {
        // Independent 90-degree rotations: local Z rotation then parent X.
        const auto p=local_deformation.vertices[i];
        const kernel::Vec3 expected{140-p.y,-40-p.z,40+p.x};
        const auto actual=view->mesh().vertices.at(range.first_vertex+i);
        check(std::hypot(expected.x-actual.x,expected.y-actual.y,expected.z-actual.z)<1e-9,
            "Nested FEM result used the wrong occurrence frame");
    }
    const auto peer_path=assembly::InstancePath{{peer}}.encoded();
    check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& reference){return reference.instance_path==peer_path;}),
        "Nested FEM removed the passive sibling");
    window.fem_show_extrema_=true;window.update_fem_result_markers();
    const auto markers=view->result_markers();check(markers.size()>=2,"Nested FEM extrema are missing");
    const auto p=local_markers[1].position,u=local_markers[1].displacement;
    check(std::hypot(markers[1].position.x-(140-p.y),markers[1].position.y-(-40-p.z),markers[1].position.z-(40+p.x))<1e-9&&
        std::hypot(markers[1].displacement.x+u.y,markers[1].displacement.y+u.z,markers[1].displacement.z-u.x)<1e-9,
        "Nested FEM marker position or displacement was not transformed");
    window.fem_probe_enabled_=true;window.update_fem_result_presentation();view->fit_all();flush();
    view->grabFramebuffer();const auto uploads=view->property("gpuMeshUploadCount");
    std::optional<QPointF> last_hit;
    for(double factor:{0.,1.,2.,.5}) {
        view->set_result_deformation(factor,false);flush();view->grabFramebuffer();
        std::optional<viewer::MeshView::ResultHit> hit;QPointF pixel;
        if(last_hit){pixel=*last_hit;hit=view->result_hit_at(pixel);}
        for(int y=25;y<view->height()-25&&!hit;y+=6)for(int x=20;x<view->width()-20&&!hit;x+=6) {
            pixel={double(x),double(y)};hit=view->result_hit_at(pixel);
        }
        check(hit&&hit->triangle<range.triangle_count&&hit->node<range.vertex_count,"Nested FEM result is not probeable");
        last_hit=pixel;
        QMouseEvent click(QEvent::MouseButtonPress,pixel,view->mapToGlobal(pixel.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view,&click);flush();
        check(window.fem_probe_selection_==std::pair{hit->triangle,hit->node},"Nested FEM mouse probe stored scene indices");
    }
    check(view->property("gpuMeshUploadCount")==uploads&&kernel::body_calculation_count.load()==calls&&
        window.workspace_.open_part(beam.document_id)->session.revision()==result_revision,
        "Nested FEM presentation rebuilt CAD, uploaded a mesh or changed the source");
    window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"fem-nested-result.png")));
    window.fem_show_extrema_=window.fem_probe_enabled_=window.show_fem_deformation_=false;
    window.fem_probe_selection_.reset();
    window.refresh_scene();flush();view->grabFramebuffer();
    const auto generated_range=view->result_mesh_range();
    check(view->triangle_scalar_field().empty()&&generated_range.first_triangle>0&&
        generated_range.triangle_count==window.active_generated_fem_mesh()->triangles.size()/3&&
        std::ranges::any_of(view->mesh().triangle_references,[&](const auto& reference){return reference.instance_path==peer_path;}),
        "Hiding nested results lost the generated mesh range or passive context");
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(beam_path))),"Cannot return to standalone FEM");
    window.activate_body(beam_fem);window.refresh_scene();flush();
}
