void verify_repeated_assembly_surface_frames(const zima::kernel::BodyResult& body) {
    using namespace zima;
    using assembly::AssemblyDocument;
    auto packet=body;
    const auto repeat=[](auto& mesh) {
        const auto triangles=mesh.triangles;
        const auto faces=mesh.triangle_references;
        mesh.triangles.clear();mesh.triangle_references.clear();
        for(std::size_t i=0;i<faces.size();++i) {
            auto source=faces[i];
            // This kernel-only prism fixture has analytic tags but no captured
            // bounded supports. Supply independent exact planes so the test
            // checks their transform without relying on display triangles.
            if(!source.exact_surface) {
                auto plane=std::make_shared<kernel::ExactSurface>();
                plane->origin={double(i)+.125,-.375,.75};
                kernel::ExactSurfaceGeometry geometry;geometry.support=std::move(plane);
                source.exact_surface=std::make_shared<const kernel::ExactSurfaceGeometry>(std::move(geometry));
            }
            for(int repeat=0;repeat<32;++repeat) {
            mesh.triangles.insert(mesh.triangles.end(),triangles.begin()+3*i,triangles.begin()+3*i+3);
            auto face=source;face.measured_area=repeat+.25;face.surface_result=repeat%2;
            // Same identity, distinct exact source: reusing the preceding tag
            // must not pin its support when the authored source changes.
            if(repeat==17 && face.exact_surface) {
                auto exact=*face.exact_surface;exact.origin.x+=3;
                face.exact_surface=std::make_shared<const kernel::ExactSurfaceGeometry>(std::move(exact));
            }
            mesh.triangle_references.push_back(std::move(face));
            }
        }
    };
    repeat(packet.mesh);repeat(packet.mesh.original_references);
    for(auto& face:packet.mesh.original_references.triangle_references)if(face.contour_surface) {
        auto support=*face.contour_surface;support.origin.y+=.25;
        face.contour_surface=std::make_shared<const kernel::SurfaceGeometry>(std::move(support));
    }
    auto inner=AssemblyDocument::create_default();
    auto leaf=AssemblyDocument::create_part_occurrence("Leaf","frame-leaf",{},packet);
    leaf.placement={4,5,6,0,0,90};inner.components.push_back(leaf);
    auto outer=AssemblyDocument::create_default();
    auto nested=AssemblyDocument::create_assembly_occurrence("Nested",inner.document_id,{},inner);
    nested.placement={-2,7,9,90,0,0};outer.components.push_back(nested);
    nested.occurrence_id="second-frame-occurrence";nested.placement.x+=100;outer.components.push_back(nested);
    const auto near=[](kernel::Vec3 a,kernel::Vec3 b) {
        require(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-9,"Assembly exact support frame changed");
    };
    std::size_t checked{};
    for(double move:{0.,19.,-7.}) {
        outer.components[0].placement.y=7+move;outer.components[1].placement.y=7+move;
        const auto scene=outer.build_drawing_scene();
        const auto reused=assembly::scene_reference_geometry(outer,outer.build_scene().original_references);
        require(document::serialize_viewer_reference_geometry(reused)==document::serialize_viewer_reference_geometry(scene.original_references),
            "Converting prepared scene references differs from rebuilding the complete exact packet");
        const auto verify=[&](const auto& source,const auto& all_tags) {
            std::vector<kernel::FaceReference> result;
            for(const auto& tag:all_tags) {
                const auto path=assembly::InstancePath::decode(tag.instance_path);
                if(path.occurrence_ids.size()==2 && path.occurrence_ids.back()==leaf.occurrence_id &&
                    std::ranges::any_of(source,[&](const auto& face){return face.owner_id==tag.owner_id&&face.semantic_key==tag.semantic_key;}))result.push_back(tag);
            }
            require(result.size()==2*source.size(),"Assembly transformed tag count changed");
            for(std::size_t i=0;i<result.size();++i) {
                const auto& original=source[i%source.size()];const auto& actual=result[i];
                const auto position=[&](kernel::Vec3 p){return kernel::Vec3{-p.y+2+(i<source.size()?0:100),1-p.z+move,p.x+14};};
                const auto direction=[](kernel::Vec3 p){return kernel::Vec3{-p.y,-p.z,p.x};};
                require(actual.owner_id==original.owner_id && actual.semantic_key==original.semantic_key &&
                    actual.instance_path==assembly::InstancePath{}.child(outer.components[i/source.size()].occurrence_id).child(leaf.occurrence_id).encoded() &&
                    actual.measured_area==original.measured_area && actual.surface_result==original.surface_result,
                    "Assembly surface transformation changed tag identity or metadata");
                const auto support=[&](const auto& a,const auto& b) {
                    require(bool(a)==bool(b),"Assembly analytic support presence changed");
                    if(a){near(a->origin,position(b->origin));near(a->axis,direction(b->axis));near(a->radial,direction(b->radial));}
                };
                support(actual.surface,original.surface);support(actual.contour_surface,original.contour_surface);
                require(bool(actual.exact_surface)==bool(original.exact_surface),"Assembly lost exact support");
                if(original.exact_surface)for(const auto uv:{std::pair{.17,.29},std::pair{.71,.83}}) {
                    const auto& source_geometry=*original.exact_surface;
                    const double u=std::lerp(source_geometry.u_min,source_geometry.u_max,uv.first);
                    const double v=std::lerp(source_geometry.v_min,source_geometry.v_max,uv.second);
                    const auto a=kernel::evaluate_exact_surface(*actual.exact_surface,u,v);
                    const auto b=kernel::evaluate_exact_surface(source_geometry,u,v);
                    near(a.point,position(b.point));near(a.du,direction(b.du));near(a.dv,direction(b.dv));near(a.normal,direction(b.normal));++checked;
                }
            }
        };
        verify(packet.mesh.triangle_references,scene.triangle_references);
        verify(packet.mesh.original_references.triangle_references,scene.original_references.triangle_references);
    }
    require(checked>1000,"Repeated Assembly exact support coverage missing");
}
