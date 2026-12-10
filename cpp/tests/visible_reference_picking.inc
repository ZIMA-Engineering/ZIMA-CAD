// Independent visibility fixtures. These triangles describe the rendered
// scene only; every returned reference must retain its authored identity.
static void verify_visible_reference_picking() {
    using namespace zima;using namespace viewer;
    kernel::ViewerMesh mesh;
    const auto plane=[&](double z,const std::string& path) {
        const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(),{{-2,-2,z},{2,-2,z},{2,2,z},{-2,2,z}});
        mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2,first,first+2,first+3});
        for(int i=0;i<2;++i)mesh.triangle_references.push_back({"part","face",path});
        mesh.edges.push_back({{{-.5,0,z},{.5,0,z}},{"part","edge",path}});
        mesh.points.push_back({{0,0,z},{"part","vertex",path},{},false});
    };
    for(int i=0;i<512;++i)plane(-double(i),"assembly/repeat-"+std::to_string(i));
    const PickingIndex index(mesh);const PickingMetadata metadata(mesh,{},&index);
    const auto kinds=std::vector{CandidateKind::Face,CandidateKind::Edge,CandidateKind::Vertex};
    const auto pick=[&](const ReferencePickQuery* query,const kernel::ViewerMesh& refs=kernel::ViewerMesh{}) {
        return filter_candidates(ordered_viewer_candidates(mesh,refs,{0,0,10},{0,0,-1},.05,
            true,false,false,&index,nullptr,{},&metadata,nullptr,query),kinds);
    };
    const auto ordinary=pick(nullptr);
    require(ordinary.size()==512*3,"Ordinary selection lost covered occurrences");
    std::size_t visited=0;
    ReferencePickQuery visible;visible.surface_alpha=[&](std::size_t){++visited;return 1.;};
    const auto first=pick(&visible);
    require(first.size()==3,"Visible placement did not retain the front face/edge/vertex");
    require(std::ranges::all_of(first,[](const auto& c){return c.instance_path=="assembly/repeat-0";}),
        "Placement offered an occluded occurrence");
    require(visited<32,"Occluded face regions were still intersected");
    for(const auto& hit:first)require(std::ranges::find(ordinary,hit)!=ordinary.end(),"Visible pick changed exact reference identity");
    ReferencePickQuery faces=visible;faces.edges=faces.points=faces.axes=false;
    visited=0;require(pick(&faces).size()==1&&visited<32,"Faces filter visited unrelated primitive families");
    auto depth_cycle=faces;depth_cycle.occluded_faces=true;
    const auto covered=pick(&depth_cycle);
    require(covered.size()==512,"Reference cycle lost covered faces of displayed bodies");
    for(std::size_t i=0;i<covered.size();++i)
        require(covered[i].instance_path=="assembly/repeat-"+std::to_string(i)&&
            covered[i].owner_id=="part"&&covered[i].semantic_key=="face"&&
            covered[i].geometry==CandidateGeometry::Display,
            "Depth cycle changed the selected face or occurrence identity");
    depth_cycle.surface_alpha=[](std::size_t triangle){return triangle<2?0.:1.;};
    const auto invisible=pick(&depth_cycle);
    require(invisible.size()==511&&invisible.front()==covered[1],
        "Invisible foreground remained in the depth cycle");
    ReferencePickQuery wire;wire.faces=false;wire.occlude=false;
    require(pick(&wire).size()==1024,"Wire entry must offer curves/points without invisible face interiors");
    ReferencePickQuery shaded=visible;shaded.material_edges=false;
    require(pick(&shaded).size()==2,"Plain shaded mode offered an undrawn material edge");
    ReferencePickQuery transparent=faces;
    transparent.surface_alpha=[](std::size_t triangle){return triangle<2?.4:1.;};
    require(pick(&transparent).size()==2,"Transparent foreground hid a visible rear face");
    transparent.surface_alpha=[](std::size_t triangle){return triangle<2?0.:1.;};
    const auto hidden=pick(&transparent);
    require(hidden.size()==1&&hidden.front().instance_path=="assembly/repeat-1","Invisible foreground remained selectable");

    // Hide/show changes the display packet; stale original faces cannot block
    // or reintroduce a removed occurrence.
    auto uncovered=mesh;uncovered.triangles.erase(uncovered.triangles.begin(),uncovered.triangles.begin()+6);
    uncovered.triangle_references.erase(uncovered.triangle_references.begin(),uncovered.triangle_references.begin()+2);
    uncovered.edges.erase(uncovered.edges.begin());uncovered.points.erase(uncovered.points.begin());
    const PickingIndex uncovered_index(uncovered,~std::size_t{},~std::size_t{},&index);
    auto offers=filter_candidates(ordered_viewer_candidates(uncovered,mesh,{0,0,10},{0,0,-1},.05,
        true,false,false,&uncovered_index,&index,{},nullptr,nullptr,&faces),{CandidateKind::Face});
    require(offers.size()==1&&offers.front().instance_path=="assembly/repeat-1","Hiding the front Part did not reveal the next support");
    depth_cycle.surface_alpha={};
    const auto displayed_only=filter_candidates(ordered_viewer_candidates(uncovered,mesh,{0,0,10},{0,0,-1},.05,
        true,false,false,&uncovered_index,&index,{},nullptr,nullptr,&depth_cycle),{CandidateKind::Face});
    require(displayed_only.size()==511&&displayed_only.front().instance_path==covered[1].instance_path&&
        displayed_only.front().owner_id==covered[1].owner_id&&displayed_only.front().semantic_key==covered[1].semantic_key&&
        displayed_only.front().distance==covered[1].distance&&
        std::ranges::none_of(displayed_only,[](const auto& hit){return hit.instance_path=="assembly/repeat-0";}),
        "Hidden Body returned through its retained original reference geometry");
    offers=filter_candidates(ordered_viewer_candidates(uncovered,mesh,{0,0,10},{0,0,-1},.05,
        true,false,false,&uncovered_index,&index,{},nullptr,nullptr,&visible),kinds);
    require(std::ranges::all_of(offers,[](const auto& c){return c.instance_path=="assembly/repeat-1";}),
        "Original edges/vertices reintroduced a hidden Part");

    // Cursor tolerance straddles a silhouette. Test the actual edge point,
    // not the material depth at the cursor several pixels beside that edge.
    kernel::ViewerMesh border;
    border.vertices={{-2,-2,0},{0,-2,0},{0,2,0},{-2,2,0}};
    border.triangles={0,1,2,0,2,3};border.triangle_references={{"front","face","front"},{"front","face","front"}};
    border.edges={{{{.02,-1,-1},{.02,1,-1}},{"rear","edge","rear"}}};
    ReferencePickQuery edge_query;edge_query.faces=edge_query.points=edge_query.axes=false;
    const auto edges=[&](ReferencePickQuery query) {return filter_candidates(ordered_viewer_candidates(border,{},
        {-.01,0,10},{0,0,-1},.05,true,false,false,nullptr,nullptr,{},nullptr,nullptr,&query),{CandidateKind::Edge});};
    require(edges(edge_query).size()==1,"Visible silhouette-adjacent edge was hidden by cursor depth");
    border.edges[0].points={{{-.02,-1,-1},{-.02,1,-1}}};
    require(edges(edge_query).empty(),"Covered edge leaked through the foreground face");
    edge_query.perspective_eye=kernel::Vec3{-.01,0,10};
    require(edges(edge_query).empty(),"Perspective picking leaked a covered edge");
    border.edges.push_back({{{-.02,-1,1},{-.02,1,1}},{"near","edge","near"}});
    const auto near_edge=edges(edge_query);
    require(near_edge.size()==1&&near_edge.front().owner_id=="near",
        "Occlusion witness for a rear edge hid a nearer support on the same ray");
    border.edges.pop_back();
    border.edges[0].overlay=true;
    require(edges(edge_query).size()==1,"Always-drawn datum overlay lost selection");
    border.points.push_back({{-.01,0,-1},{"datum","point",{}},{},true});
    ReferencePickQuery datum_query;datum_query.faces=datum_query.edges=datum_query.axes=false;
    require(filter_candidates(ordered_viewer_candidates(border,{}, {-.01,0,10},{0,0,-1},.05,
        true,false,false,nullptr,nullptr,{},nullptr,nullptr,&datum_query),{CandidateKind::Vertex}).size()==1,
        "Always-drawn datum point lost reference entry");

    // Display-only geometry still occludes even when it has no selectable CAD
    // identity. A construction-plane interior does the opposite: no occlusion.
    kernel::ViewerMesh blocker;
    blocker.vertices={{-1,-1,0},{1,-1,0},{0,1,0},{-1,-1,-1},{1,-1,-1},{0,1,-1}};
    blocker.triangles={0,1,2,3,4,5};blocker.triangle_references={{},{"rear","face","rear"}};
    const auto block_faces=[&] {return filter_candidates(ordered_viewer_candidates(blocker,{}, {0,0,10},{0,0,-1},.05,
        true,false,false,nullptr,nullptr,{},nullptr,nullptr,&faces),{CandidateKind::Face});};
    require(block_faces().empty(),"Non-reference display material became transparent to reference entry");
    blocker.triangle_references[0]={"datum","plane",{}};
    require(block_faces().size()==1,"An undrawn datum-plane interior blocked material selection");
    kernel::ViewerMesh stale;
    stale.points.push_back({{0,0,1},{"hidden-body","step:vertex:1",{}}});
    stale.edges.push_back({{{-.5,0,1},{.5,0,1}},{"hidden-body","step:edge:1",{}}});
    const auto stale_hits=ordered_viewer_candidates(blocker,stale,{0,0,10},{0,0,-1},.05,
        true,false,false,nullptr,nullptr,{},nullptr,nullptr,&visible);
    require(std::ranges::none_of(stale_hits,[](const auto& hit){return hit.owner_id=="hidden-body";}),
        "Undrawn original vertices/edges leaked into visible reference picking");

    // Two occurrences of the same plane may have different tessellation and
    // triangle arithmetic. Keep both identities in the nearest-depth tie, but
    // never expose a separate layer behind them. This is display visibility,
    // not the mathematical tolerance used to resolve the selected CAD face.
    {
        kernel::ViewerMesh overlap;
        const auto place=[](kernel::Vec3 p) {
            const auto c=std::cos(.713),s=std::sin(.713),d=std::cos(.319),t=std::sin(.319);
            p={c*p.x-s*p.y,s*p.x+c*p.y,p.z};
            return kernel::Vec3{1.e6+p.x,-2.e6+d*p.y-t*p.z,3.e6+t*p.y+d*p.z};
        };
        for(int layer=0;layer<3;++layer) {
            const auto offset=static_cast<std::uint32_t>(overlap.vertices.size());
            const double z=layer==2?-1.e-4:0.;
            for(const auto point:{kernel::Vec3{-2,-2,z},kernel::Vec3{2,-2,z},kernel::Vec3{2,2,z},kernel::Vec3{-2,2,z}})
                overlap.vertices.push_back(place(point));
            const std::array<std::uint32_t,6> triangles=layer==1?std::array<std::uint32_t,6>{0,1,3,1,2,3}:
                std::array<std::uint32_t,6>{0,1,2,0,2,3};
            for(const auto i:triangles)overlap.triangles.push_back(offset+i);
            for(int i=0;i<2;++i)overlap.triangle_references.push_back({"shared-part","same-face","overlap-"+std::to_string(layer)});
        }
        const auto origin=place({.31,.27,10}),target=place({.31,.27,0});
        const kernel::Vec3 direction{(target.x-origin.x)/10,(target.y-origin.y)/10,(target.z-origin.z)/10};
        const PickingIndex spatial(overlap);
        const auto query=[&](const PickingIndex* index) {
            return ordered_viewer_candidates(overlap,{},origin,direction,.05,true,false,false,
                index,nullptr,{},nullptr,nullptr,&faces);
        };
        const auto hits=query(&spatial);
        require(hits==query(nullptr)&&hits.size()==2&&hits[0].instance_path=="overlap-0"&&hits[1].instance_path=="overlap-1",
            "Coincident visible faces lost an occurrence identity or exposed a rear layer");
        auto all=faces;all.edges=all.points=all.axes=true;
        const auto mixed=ordered_viewer_candidates(overlap,{},origin,direction,.05,true,false,false,
            &spatial,nullptr,{},nullptr,nullptr,&all);
        require(mixed==hits,"Mixed reference cycling changed the stable coincident face order");
    }

    // Dense regions refine lazily. Compare every indexed result to a linear
    // triangle scan, then change source vertices and reuse the coarse index.
    auto dense=mesh;
    while(dense.triangle_references.size()<=4096) {
        const auto first=static_cast<std::uint32_t>(dense.vertices.size());
        const double z=-1001.-dense.triangle_references.size();
        dense.vertices.insert(dense.vertices.end(),{{-2,-2,z},{2,-2,z},{2,2,z}});
        dense.triangles.insert(dense.triangles.end(),{first,first+1,first+2});
        dense.triangle_references.push_back({});
    }
    for(auto& reference:dense.triangle_references)reference={"dense","face","occurrence"};
    const PickingIndex dense_index(dense);
    const auto dense_pick=[&](const PickingIndex* spatial,kernel::Vec3 origin,kernel::Vec3 direction) {
        return ordered_viewer_candidates(dense,{},origin,direction,.05,true,false,false,
            spatial,nullptr,{},nullptr,nullptr,&faces);
    };
    for(int y=0;y<8;++y)for(int x=0;x<8;++x) {
        const kernel::Vec3 origin{-1.75+x*.5,-1.75+y*.5,10};
        for(const auto direction:{kernel::Vec3{0,0,-1},kernel::Vec3{.01,-.02,-1}})
            require(dense_pick(&dense_index,origin,direction)==dense_pick(nullptr,origin,direction),
                "Refined triangle regions changed visible face identity or distance");
    }
    for(std::size_t i=0;i<4;++i)dense.vertices[i].z=-1000;
    const PickingIndex changed_index(dense,~std::size_t{},~std::size_t{},&dense_index);
    const auto changed=dense_pick(&changed_index,{.25,.17,10},{0,0,-1});
    require(changed==dense_pick(nullptr,{.25,.17,10},{0,0,-1})&&changed.size()==1&&changed.front().geometry_index==2,
        "Changed geometry reused a stale refined triangle region");

    // The full reference picker is measured after index/metadata preparation,
    // including hit generation, identity handling, ordering and kind filtering.
    const auto measure=[&](const ReferencePickQuery* query) {
        const auto begin=std::chrono::steady_clock::now();std::size_t count=0;
        for(int i=0;i<20;++i)count+=pick(query).size();
        require(count>0,"Picking benchmark produced no result");
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()/20.;
    };
    std::cout<<"Visible reference picking, 512 overlapping occurrences: ordinary_ms="<<measure(nullptr)
        <<" visible_ms="<<measure(&visible)<<" faces_ms="<<measure(&faces)<<'\n';
}
