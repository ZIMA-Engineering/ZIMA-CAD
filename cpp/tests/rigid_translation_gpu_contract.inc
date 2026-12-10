// Compare the incremental renderer against an independently translated input
// published through the ordinary path. No document calculation uses this mesh.
void verify_rigid_translation(QApplication& application) {
    constexpr const char* path="4:part";
    kernel::ViewerMesh source;
    constexpr unsigned count=48;
    for(unsigned z=0;z<2;++z)for(unsigned i=0;i<count;++i) {
        const double a=2*std::numbers::pi*i/count;
        source.vertices.push_back({10*std::cos(a),10*std::sin(a),z?7.:-7.});
    }
    for(unsigned i=0;i<count;++i) {
        const auto j=(i+1)%count;
        source.triangles.insert(source.triangles.end(),{i,j,i+count,j,j+count,i+count});
        source.triangle_references.insert(source.triangle_references.end(),2,{"body","cylinder",path});
    }
    auto surface=std::make_shared<kernel::SurfaceGeometry>();
    surface->kind=kernel::SurfaceGeometry::Kind::Cylinder;surface->radius=10;surface->axis={0,0,1};
    for(auto& face:source.triangle_references)face.surface=surface;
    for(unsigned z=0;z<2;++z) {
        kernel::ViewerEdge edge;edge.reference={"body",z?"top":"bottom",path};
        for(unsigned i=0;i<=count;++i)edge.points.push_back(source.vertices[z*count+i%count]);
        source.edges.push_back(std::move(edge));
    }
    kernel::ViewerEdge spline{{{-4,0,9},{0,2,9},{4,0,9}},{"curve","spline",path}};
    kernel::BSplineGeometry exact;exact.degree=2;exact.poles=spline.points;
    exact.weights={1,1,1};exact.knots={0,0,0,1,1,1};spline.exact_spline=exact;
    source.edges.push_back(spline);
    source.vertices.push_back({2,3,4}); // Unused authored sample still follows its source.
    source.points.push_back({{0,0,0},{"body:origin","origin:point",path}});
    source.axes.push_back({{0,0,0},{0,0,1},10.,{"axis","axis",path}});
    kernel::ViewerEdge plane{{{-5,-5,2},{5,-5,2},{5,5,2},{-5,5,2},{-5,-5,2}},
        {"datum","origin:plane:xy",path}};
    plane.overlay=true;source.edges.push_back(plane);
    source.axes.push_back({{0,0,2},{0,0,1},10.,{"datum","origin:axis:z",path}});
    source.original_references.vertices=source.vertices;
    source.original_references.triangles=source.triangles;
    source.original_references.triangle_references=source.triangle_references;
    source.original_references.edges=source.edges;
    source.original_references.points=source.points;source.original_references.axes=source.axes;
    // Assembly build_scene prefixes its own datum faces before component data.
    const auto reference_tail=source.original_references.vertices.size();
    for(auto& index:source.original_references.triangles)index+=3;
    source.original_references.vertices.insert(source.original_references.vertices.begin(),
        {{-25,-25,0},{-20,-25,0},{-25,-20,0}});
    source.original_references.triangles.insert(source.original_references.triangles.begin(),{0,1,2});
    source.original_references.triangle_references.insert(source.original_references.triangle_references.begin(),
        {"root","fixed-plane",{}});
    // Stationary root construction geometry must not follow the occurrence.
    source.edges.push_back({{{-15,-15,-9},{15,-15,-9}},{"root","fixed",{}}});
    const auto single=source;
    std::optional<qulonglong> expected_upload;
    // Keep an independent smooth, stationary occurrence, including an unused
    // authored sample. It overlaps the moved part during the tested offsets.
    // Distinct topology owner keys prove that no cross-occurrence adjacency
    // may appear/disappear when the coordinates change.
    for(unsigned material_case=0;material_case<4;++material_case) {
    const bool mixed_material=material_case!=0;
    source=single;
    std::size_t moving_begin=0,moving_reference_begin=3;
    if(mixed_material) {
        auto stationary=single;
        const auto make_stationary=[&](auto& mesh,bool display) {
            for(auto& face:mesh.triangle_references) {
                face.owner_id=(material_case==2?"stationary:domain|":"stationary:")+face.owner_id;
                face.instance_path="5:fixed";
                if(material_case==3&&display){face.owner_id.clear();face.semantic_key.clear();}
            }
            for(auto& edge:mesh.edges) {edge.reference.owner_id="stationary:"+edge.reference.owner_id;edge.reference.instance_path="5:fixed";}
            for(auto& point:mesh.points) {point.reference.owner_id="stationary:"+point.reference.owner_id;point.reference.instance_path="5:fixed";}
            for(auto& axis:mesh.axes) {axis.reference.owner_id="stationary:"+axis.reference.owner_id;axis.reference.instance_path="5:fixed";}
        };
        make_stationary(stationary,true);make_stationary(stationary.original_references,false);
        // Standalone spline wires have no material faces in this owner domain.
        // Repeated wire owners must not falsely imply shared body adjacency.
        stationary.edges[2].reference.owner_id="curve";
        stationary.original_references.edges[2].reference.owner_id="curve";
        moving_begin=stationary.vertices.size();moving_reference_begin+=stationary.original_references.vertices.size();
        stationary.vertices.insert(stationary.vertices.end(),source.vertices.begin(),source.vertices.end());
        for(const auto index:source.triangles)stationary.triangles.push_back(static_cast<std::uint32_t>(moving_begin)+index);
        stationary.triangle_references.insert(stationary.triangle_references.end(),source.triangle_references.begin(),source.triangle_references.end());
        document::append_component_mesh(stationary,source);source=std::move(stationary);
    }
    const std::array<std::size_t,2> tails{source.vertices.size()-moving_begin,reference_tail};
    const auto packet=[](const auto& mesh) {kernel::BodyResult value;value.mesh=mesh;return document::serialize_body_result(value,false);};
    const auto untouched=packet(source);
    const auto translated=[&](kernel::Vec3 offset) {
        auto result=source;
        const auto point=[&](kernel::Vec3& p){p={p.x+offset.x,p.y+offset.y,p.z+offset.z};};
        const auto geometry=[&](auto& mesh,std::size_t begin) {
            for(std::size_t i=begin;i<mesh.vertices.size();++i)point(mesh.vertices[i]);
            for(auto& edge:mesh.edges)if(edge.reference.instance_path==path) {
                for(auto& p:edge.points)point(p);
                if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)point(p);
            }
            for(auto& p:mesh.points)if(p.reference.instance_path==path)point(p.position);
            for(auto& a:mesh.axes)if(a.reference.instance_path==path)point(a.point);
        };
        geometry(result,moving_begin);geometry(result.original_references,moving_reference_begin);return result;
    };
    const auto equivalent=[](const auto& self,const nlohmann::json& a,const nlohmann::json& b)->bool {
        if(a.is_number()&&b.is_number())return std::abs(a.get<double>()-b.get<double>())<=1e-10;
        if(a.type()!=b.type()||a.size()!=b.size())return false;
        if(a.is_array()) {for(std::size_t i=0;i<a.size();++i)if(!self(self,a[i],b[i]))return false;return true;}
        if(a.is_object()) {for(auto i=a.begin();i!=a.end();++i)if(!b.contains(i.key())||!self(self,i.value(),b.at(i.key())))return false;return true;}
        return a==b;
    };
    viewer::MeshView incremental,fresh;incremental.resize(640,480);fresh.resize(640,480);
    incremental.show();fresh.show();QCursor::setPos(fresh.mapToGlobal(QPoint(-30,-30)));
    const auto frame=[&](auto& view){application.processEvents();auto image=view.grabFramebuffer();check(!image.isNull(),"Translation test has no GPU frame");return image;};
    const auto compare_frames=[&] {
        const auto a=frame(incremental),b=frame(fresh);check(a.size()==b.size(),"Translation framebuffer sizes differ");
        std::size_t changed=0;
        for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x) {
            const auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);
            if(std::max({std::abs(p.red()-q.red()),std::abs(p.green()-q.green()),std::abs(p.blue()-q.blue())})>8)++changed;
        }
        if(changed>std::size_t(a.width()*a.height())/1000) {
            a.save("rigid-translation-incremental.png");b.save("rigid-translation-ordinary.png");
            throw std::runtime_error("Translation differs from ordinary GPU frame: pixels="+std::to_string(changed));
        }
    };
    unsigned comparisons=0;
    for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges,
            viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
        incremental.set_mesh(source);incremental.fit_all();incremental.set_display_mode(mode);frame(incremental);
        check(incremental.retain_scene_on_replacement("translation-before"),"Cannot retain original translation scene");
        fresh.set_mesh(source);fresh.fit_all();frame(fresh);
        auto camera=incremental.camera_state();
        const auto uploads=incremental.property("gpuMeshUploadCount").toULongLong();
        const auto adjacency=incremental.property("gpuAdjacencyBuildCount").toULongLong();
        kernel::Vec3 previous{};
        for(const auto offset:{kernel::Vec3{1.25,-.75,.5},kernel::Vec3{2.5,1.5,-1},kernel::Vec3{1.25,-.75,.5},kernel::Vec3{}}) {
            check(incremental.translate_prepared_occurrence(path,{offset.x-previous.x,offset.y-previous.y,offset.z-previous.z},
                    tails),
                "Eligible rigid translation was rejected");previous=offset;
            fresh.set_mesh(translated(offset),false);fresh.set_camera_state(camera);fresh.set_display_mode(mode);
            check(equivalent(equivalent,packet(incremental.mesh()),packet(fresh.mesh())),
                "Translation changed native identities, exact spline data or reference coordinates");
            compare_frames();
            check(incremental.property("gpuMeshUploadCount").toULongLong()==uploads&&
                incremental.property("gpuAdjacencyBuildCount").toULongLong()==adjacency,
                "Rigid translation rebuilt material normals or adjacency");
            const auto uploaded=incremental.property("rigidTranslationFloatCount").toULongLong();
            if(!expected_upload)expected_upload=uploaded;
            check(uploaded==*expected_upload,"Rigid translation uploaded stationary material or lines");
            // Rebuilding selection indices must use the translated coordinates.
            for(int y=23;y<480;y+=37)for(int x=19;x<640;x+=43) {
                const auto keys=[](const auto& candidates) {
                    std::set<std::tuple<int,int,std::string,std::string,std::string>> values;
                    for(const auto& c:candidates)values.emplace(int(c.kind),int(c.geometry),c.owner_id,c.semantic_key,c.instance_path);
                    return values;
                };
                check(keys(incremental.selection_candidates_at({double(x),double(y)}))==keys(fresh.selection_candidates_at({double(x),double(y)})),
                    "Translation retained stale picking coordinates or occurrence identity");
            }
            ++comparisons;
        }
        check(incremental.translate_prepared_occurrence(path,{1.25,-.75,.5},tails),
            "Final translated history sample failed");frame(incremental);
        const auto moved=packet(incremental.mesh());
        camera[4]*=1.17f;camera[7]*=1.17f;
        incremental.set_camera_state(camera);frame(incremental);
        check(incremental.restore_retained_scene("translation-before","translation-after"),"Cannot restore original translation scene");
        fresh.set_mesh(source,false);fresh.set_camera_state(camera);fresh.set_display_mode(mode);compare_frames();
        check(equivalent(equivalent,packet(incremental.mesh()),packet(fresh.mesh())),"First translation corrupted retained original coordinates");
        check(incremental.restore_retained_scene("translation-after","translation-before"),"Cannot redo translated scene");
        fresh.set_mesh(translated({1.25,-.75,.5}),false);fresh.set_camera_state(camera);compare_frames();
        check(equivalent(equivalent,packet(incremental.mesh()),moved),"Translated scene history changed coordinates or identity");
        incremental.discard_retained_scene("translation-before");
        // A later gesture retains a nonzero absolute position in the same
        // prepared coordinates. Restoring it must not accumulate inverse deltas.
        check(incremental.retain_scene_on_replacement("translation-second"),"Cannot retain second gesture");
        check(incremental.translate_prepared_occurrence(path,{.375,.25,-.125},tails),"Second gesture failed");
        check(incremental.restore_retained_scene("translation-second","translation-second-after"),
            "Cannot restore second gesture");
        check(equivalent(equivalent,packet(incremental.mesh()),moved),"Second gesture restore drifted");
        compare_frames();
        // An ordinary source publication invalidates pointer-based retention,
        // even if the replacement has the same topology and occurrence IDs.
        incremental.set_mesh(source,false);frame(incremental);
        const auto replacement=packet(incremental.mesh());
        check(!incremental.has_retained_scene("translation-second-after")&&
            !incremental.restore_retained_scene("translation-second-after")&&
            packet(incremental.mesh())==replacement,"Stale translation retention replaced a new scene");
    }
    if(material_case==3)for(const bool moving_wire:{true,false}) {
        const auto initial=source;
        const auto first=source.vertices[source.triangles[0]];
        // Both occurrences start with the same cylinder. Pick an exact side
        // segment shared by the opposing material, then separate it by 40 mm.
        const auto second=source.vertices[source.triangles[1]];
        const double offset=moving_wire?-40.:40.;
        kernel::ViewerEdge crossing{{{first.x+offset,first.y,first.z},
            {second.x+offset,second.y,second.z}},
            {moving_wire?"":"body","",moving_wire?path:"5:fixed"}};
        source.edges.push_back(crossing);
        incremental.set_mesh(source);incremental.fit_all();incremental.set_display_mode(viewer::DisplayMode::ShadedWithEdges);
        frame(incremental);const auto camera=incremental.camera_state();
        check(incremental.translate_prepared_occurrence(path,{1,0,0},tails),
            "Separated cross-domain topology unnecessarily rejected translation");
        fresh.set_mesh(source);fresh.fit_all();fresh.set_camera_state(camera);
        fresh.set_mesh(translated({1,0,0}),false);
        fresh.set_display_mode(viewer::DisplayMode::ShadedWithEdges);compare_frames();
        check(equivalent(equivalent,packet(incremental.mesh()),packet(fresh.mesh())),
            "Separated topology translation changed native geometry");
        const auto before_collision=packet(incremental.mesh());
        check(!incremental.translate_prepared_occurrence(path,{39,0,0},tails)&&
            packet(incremental.mesh())==before_collision,
            "Translated topology collision was accepted or changed the packet");
        compare_frames();
        // A coincident initial segment can already suppress an ordinary
        // candidate. Moving away must also fall back instead of retaining it.
        auto coincident=translated({40,0,0});incremental.set_mesh(coincident);frame(incremental);
        const auto before_separation=packet(incremental.mesh());
        check(!incremental.translate_prepared_occurrence(path,{1,0,0},tails)&&
            packet(incremental.mesh())==before_separation,
            "Initial topology collision allowed stale adjacency after separation");
        source=initial;
    }
    auto mixed=source;
    std::ranges::find_if(mixed.triangle_references,[](const auto& face){return face.instance_path==path;})->instance_path="5:other";
    incremental.set_mesh(mixed);frame(incremental);const auto mixed_before=packet(incremental.mesh());
    check(!incremental.translate_prepared_occurrence(path,{1,2,3})&&packet(incremental.mesh())==mixed_before,
        "Mixed material was translated without an independent adjacency partition");
    if(material_case==2) {
        auto collision=source;
        std::ranges::find_if(collision.triangle_references,[](const auto& face){return face.instance_path=="5:fixed";})->owner_id="body|stationary";
        incremental.set_mesh(collision);frame(incremental);const auto previous=packet(incremental.mesh());
        check(!incremental.translate_prepared_occurrence(path,{1,2,3},tails)&&packet(incremental.mesh())==previous,
            "Composite owner prefix crossed the moving/stationary adjacency boundary");
        collision=source;
        std::ranges::find_if(collision.edges,[](const auto& edge){return !edge.overlay&&edge.reference.instance_path=="5:fixed";})->reference.owner_id="body";
        incremental.set_mesh(collision);frame(incremental);const auto topology_before=packet(incremental.mesh());
        check(!incremental.translate_prepared_occurrence(path,{1,2,3},tails)&&packet(incremental.mesh())==topology_before,
            "Stationary topology entered the moving material adjacency domain");
    }
    check(packet(source)==untouched,"Rigid preview modified its source document packet");
    std::cout<<"Rigid translation ("<<std::array{"whole occurrence","independent mixed","composite stationary","unreferenced stationary"}[material_case]<<"): "<<comparisons
        <<" ordinary-frame/complete-packet/picking comparisons, five modes, repeated moves and return, unchanged source, ambiguous-ownership rejection passed\n";
    }
}
