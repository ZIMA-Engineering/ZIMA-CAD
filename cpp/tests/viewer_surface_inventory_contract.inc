// Compare the packet lookup with an independent linear inventory. Metadata is
// deliberately sparse and can arrive after an empty tag with the same identity.
void viewer_surface_inventory_contract() {
    k::ViewerMesh mesh;
    auto plane=std::make_shared<k::SurfaceGeometry>();
    plane->kind=k::SurfaceGeometry::Kind::Plane;plane->axis={0,0,1};
    auto changed=std::make_shared<k::SurfaceGeometry>(*plane);changed->origin.z=7;
    for(int occurrence=0;occurrence<3;++occurrence)for(int id=0;id<64;++id) {
        k::FaceReference face{"shared-part","face:"+std::to_string(id),"occurrence:"+std::to_string(occurrence)};
        face.sheet_owner="source-region";face.measured_area=13.+id;
        face.display_owner_id="authored-feature";face.surface_result=id%2!=0;
        face.continuation_group=std::make_shared<const std::string>("same-support");
        if(id%3==0)face.surface=plane;
        for(int repeat=0;repeat<96;++repeat)mesh.triangle_references.push_back(face);
        face.surface.reset();mesh.original_references.triangle_references.push_back(face);
        if(id%2)face.contour_surface=plane;else face.surface=plane;
        for(int repeat=0;repeat<16;++repeat)mesh.original_references.triangle_references.push_back(face);
    }
    auto historical=mesh.triangle_references.front();historical.semantic_key="removed-face";
    historical.surface=changed;mesh.original_references.triangle_references.push_back(historical);
    const auto same=[](const k::FaceReference& a,const k::FaceReference& b) {
        return a==b&&a.surface==b.surface&&a.contour_surface==b.contour_surface&&
            a.exact_surface==b.exact_surface&&a.measured_area==b.measured_area&&
            a.surface_result==b.surface_result&&a.sheet_role==b.sheet_role&&
            a.sheet_thickness==b.sheet_thickness&&a.sheet_owner==b.sheet_owner&&
            a.display_owner_id==b.display_owner_id&&a.continuation_group==b.continuation_group;
    };
    for(int order=0;order<3;++order) {
        if(order==1) {
            // Repeated visits to an earlier identity, rather than face runs.
            auto grouped=mesh.triangle_references;
            for(std::size_t i=0;i<grouped.size();++i)
                mesh.triangle_references[i]=grouped[(i%192)*96+i/192];
        }else if(order==2) {
            // A new packet must expose the new support and current face set.
            for(auto& face:mesh.original_references.triangle_references) {
                if(face.surface)face.surface=changed;
                if(face.contour_surface)face.contour_surface=changed;
            }
            const auto removed=std::ranges::remove_if(mesh.triangle_references,[](const auto& face){return face.semantic_key=="face:1";});
            mesh.triangle_references.erase(removed.begin(),removed.end());
        }
        for(bool filtered:{false,true}) {
            const std::function<bool(const k::FaceReference&)> allowed=[&](const auto& face) {
                return !filtered||face.instance_path=="occurrence:1";
            };
            std::vector<k::FaceReference> expected;
            for(const auto& face:mesh.triangle_references)
                if(allowed(face)&&std::ranges::find(expected,face)==expected.end())expected.push_back(face);
            for(const auto& source:mesh.original_references.triangle_references) {
                const auto found=std::ranges::find(expected,source);
                if(found!=expected.end()&&!found->surface&&!found->contour_surface) {
                    found->surface=source.surface;found->contour_surface=source.contour_surface;
                }
            }
            const auto actual=k::viewer_surface_references(mesh,allowed);
            require(actual.size()==expected.size(),"Surface inventory added a historical or filtered face");
            for(std::size_t i=0;i<expected.size();++i)
                require(same(actual[i],expected[i]),"Surface inventory changed identity order or native metadata");
            const std::vector<k::FaceReference> selected{actual[2],actual[0],actual[2]};
            const auto coverage=k::continued_viewer_surfaces_from_faces(mesh,actual,selected,.001);
            const auto complete=k::continued_viewer_surfaces(mesh,selected,.001,allowed);
            require(coverage==complete,"Prepared surface inventory changed continuation order");
            for(const auto& face:coverage)
                require(face.instance_path==selected.front().instance_path,"Continuation crossed an occurrence boundary");
        }
    }
    std::cout<<"Viewer surface inventory: six order/filter/source-change cases passed\n";
}
