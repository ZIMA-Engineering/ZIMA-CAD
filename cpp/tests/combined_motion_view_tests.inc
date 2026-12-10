void combined_motion(QApplication& app) {
    auto part=document::PartDocument::create_default();part.history={test::circular_feature(part,8,24)};
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Cylinder"));
    graph.insert({document::PartHistoryKind::Feature,part.history[0].id});part.set_body_history(graph);
    kernel::OcctKernel engine;const auto calculated=engine.evaluate_history(part.kernel_operations());
    auto doc=AssemblyDocument::create_default();
    for(int i=0;i<3;++i) {
        auto occurrence=AssemblyDocument::create_part_occurrence("Repeated curved Body",part.document_id,{},calculated.back());
        occurrence.placement.x=30.*i;doc.components.push_back(occurrence);
    }
    const auto original=material(doc.build_scene());
    std::array<std::string,3> ids;for(int i=0;i<3;++i)ids[i]=InstancePath{}.child(doc.components[i].occurrence_id).encoded();
    const auto slot=[&](const std::string& path){for(std::size_t i=0;i<ids.size();++i)if(path.starts_with(ids[i]))return i;throw std::runtime_error("Unknown combined fixture occurrence");};
    std::vector<std::size_t> owners(original.vertices.size(),3);
    for(std::size_t t=0;t<original.triangle_references.size();++t)for(unsigned j=0;j<3;++j) {
        const auto vertex=original.triangles[3*t+j];const auto owner=slot(original.triangle_references[t].instance_path);
        check(owners[vertex]==3||owners[vertex]==owner,"Fixture shares vertices across occurrences");owners[vertex]=owner;
    }
    viewer::MeshView actual,expected;for(auto* view:{&actual,&expected}){view->resize(640,480);view->set_mesh(original);view->show();}
    app.processEvents();actual.fit_all();expected.set_camera_state(actual.camera_state());actual.grabFramebuffer();expected.grabFramebuffer();
    check(!original.triangles.empty()&&original.triangle_references.size()*3==original.triangles.size(),"Combined fixture has no material triangles");
    check(std::ranges::all_of(original.triangle_references,[](const auto& r){return r.valid();}),"Combined fixture has invalid native faces");
    check(std::ranges::none_of(original.edges,[](const auto& e){return e.overlay||e.annotation;}),"Combined fixture retained annotation edges");
    check(actual.mesh().vertices==original.vertices&&actual.mesh().triangles==original.triangles&&actual.mesh().triangle_references==original.triangle_references,"View modified combined fixture geometry");
    for(std::size_t i=0;i<original.edges.size();++i)check(actual.mesh().edges[i].reference==original.edges[i].reference&&actual.mesh().edges[i].points==original.edges[i].points,"View modified combined fixture edges");
    const auto contract=actual.selection_contract();check(actual.begin_deformation({},original),"Combined deformation preparation failed");
    check(actual.begin_rigid_motion({ids[0],ids[1]}),"Combined rigid preparation failed");
    const auto uploads=actual.property("gpuMeshUploadCount").toULongLong();
    std::array<kernel::RigidTransform,2> poses;std::size_t frames{};
    kernel::ViewerMesh final_region;
    for(bool perspective:{false,true})for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded})for(int step=0;step<4;++step) {
        auto region=original;
        const auto deform=[&](kernel::Vec3 p,std::size_t owner){if(owner<2)p.z*=1+(owner?-.12:.2)*step;return p;};
        for(std::size_t v=0;v<region.vertices.size();++v)region.vertices[v]=deform(region.vertices[v],owners[v]);
        for(auto& edge:region.edges)for(auto& p:edge.points)p=deform(p,slot(edge.reference.instance_path));
        poses={kernel::RigidTransform{kernel::inertia_frame({step*7.,step*11.,step*-8.}),{step*3.,step*2.,step*4.}},
            kernel::RigidTransform{kernel::inertia_frame({step*-13.,step*5.,step*9.}),{step*-2.,step*3.,step*-1.}}};
        check(actual.set_deformed_region(region)&&actual.set_rigid_motion_poses(poses),"Combined motion update rejected");
        auto oracle=region;for(std::size_t v=0;v<oracle.vertices.size();++v)if(owners[v]<2)oracle.vertices[v]=poses[owners[v]].point(oracle.vertices[v]);
        for(auto& edge:oracle.edges)if(const auto owner=slot(edge.reference.instance_path);owner<2)for(auto& p:edge.points)p=poses[owner].point(p);
        for(auto* view:{&actual,&expected}){view->set_projection_mode(perspective?viewer::ProjectionMode::Perspective:viewer::ProjectionMode::Orthographic);view->set_display_mode(mode);}
        expected.set_mesh(std::move(oracle),false);expected.set_camera_state(actual.camera_state());
        equivalent(actual.grabFramebuffer(),expected.grabFramebuffer());++frames;
        check(actual.property("gpuMeshUploadCount").toULongLong()==uploads,"Combined frame rebuilt full GPU geometry");
        check(actual.mesh().vertices==region.vertices,"Rigid motion was baked into deformation coordinates");
        final_region=std::move(region);
    }
    // Replacing a grown display packet retains the accepted rigid palette.
    // Here splitting one native-faced triangle supplies a deterministic budget
    // change independent of the Part bend-refinement implementation.
    const auto a=final_region.triangles[0],b=final_region.triangles[1],c=final_region.triangles[2];
    const auto p=final_region.vertices[a],q=final_region.vertices[b],r=final_region.vertices[c];
    const auto center=static_cast<std::uint32_t>(final_region.vertices.size());
    final_region.vertices.push_back({(p.x+q.x+r.x)/3,(p.y+q.y+r.y)/3,(p.z+q.z+r.z)/3});
    final_region.triangles[2]=center;final_region.triangles.insert(final_region.triangles.end(),{b,c,center,c,a,center});
    const auto face=final_region.triangle_references[0];final_region.triangle_references.insert(final_region.triangle_references.end(),{face,face});
    check(actual.replace_deformation_scene(final_region,{},final_region)&&actual.rigid_motion_active(),"Topology refinement lost combined rigid palette");
    const auto current_vertices=actual.mesh().vertices;
    check(!actual.replace_deformation_scene(final_region,{1,0,0,0},final_region)&&actual.rigid_motion_active()&&actual.mesh().vertices==current_vertices,
        "Rejected refined scene did not restore combined motion");
    check(!actual.set_command_reference_mesh({},{}),"Displaced geometry exposed ordinary reference entry");
    actual.end_deformation();check(!actual.deformation_active()&&!actual.rigid_motion_active()&&actual.selection_contract()==contract,"Combined exit retained private interaction state");
    actual.set_mesh(original,false);check(actual.mesh().vertices==original.vertices,"Combined preview changed nominal geometry");
    std::cout<<frames<<" combined curved frames: two independent deformations and rigid poses, passive repeated Part, all display/projection modes, refinement/rollback and reference-entry exclusion passed\n";
}
