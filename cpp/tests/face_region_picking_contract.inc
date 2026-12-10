static void verify_face_region_picking() {
    using namespace zima;
    kernel::ViewerMesh base;
    const auto triangle=[&](kernel::Vec3 a,kernel::Vec3 b,kernel::Vec3 c,kernel::FaceReference face) {
        const auto start=static_cast<std::uint32_t>(base.vertices.size());
        base.vertices.insert(base.vertices.end(),{a,b,c});base.triangles.insert(base.triangles.end(),{start,start+1,start+2});
        base.triangle_references.push_back(std::move(face));
    };
    for(int segment=0;segment<64;++segment) {
        const double a=segment*2*std::numbers::pi/64,b=(segment+1)*2*std::numbers::pi/64;
        const kernel::Vec3 p{2*std::cos(a),2*std::sin(a),5},q{6*std::cos(a),6*std::sin(a),5},
            r{6*std::cos(b),6*std::sin(b),5},s{2*std::cos(b),2*std::sin(b),5};
        triangle(p,q,r,{"holed","annulus","first"});triangle(p,r,s,{"holed","annulus","first"});
    }
    triangle({-8,-8,0},{8,-8,0},{8,8,0},{"back","plane","second"});
    triangle({-8,-8,0},{8,8,0},{-8,8,0},{"back","plane","second"});
    for(int occurrence=0;occurrence<2;++occurrence)for(int ring=0;ring<16;++ring)for(int segment=0;segment<64;++segment) {
        const double a=segment*2*std::numbers::pi/64,b=(segment+1)*2*std::numbers::pi/64;
        const double x=40+20*occurrence,z=double(ring);
        const kernel::Vec3 p{x+5*std::cos(a),5*std::sin(a),z},q{x+5*std::cos(b),5*std::sin(b),z},
            r{q.x,q.y,z+1},s{p.x,p.y,z+1};
        const kernel::FaceReference face{"rounded","curved-face",occurrence?"repeated/b":"repeated/a"};
        triangle(p,q,r,face);triangle(p,r,s,face);
    }
    const viewer::PickingIndex retained(base);
    const auto hole=viewer::ordered_ray_candidates(base,{0,0,20},{0,0,-1},true,&retained);
    require(hole.size()==1&&hole.front().reference.owner_id=="back","Face-region envelope filled a hole or lost the face behind it");
    std::size_t comparisons{};
    for(int edit=0;edit<12;++edit) {
        auto mesh=base;
        auto dynamic=std::numeric_limits<std::size_t>::max();
        if(edit==1)for(auto& face:mesh.triangle_references)face.owner_id="changed:"+face.owner_id;
        if(edit==2)for(std::size_t i=0;i<mesh.triangle_references.size();++i)mesh.triangle_references[i].semantic_key+=":"+std::to_string(i%3);
        if(edit==3)for(std::size_t i=0;i<mesh.vertices.size();i+=5)mesh.vertices[i].z+=.125;
        if(edit==4)for(auto& point:mesh.vertices)point.x+=11;
        if(edit==5){mesh.triangles[111]=999999;mesh.triangles[630]=999999;}
        if(edit==6)dynamic=135;
        if(edit==7){mesh.triangles.resize(3*139);mesh.triangle_references.resize(139);}
        if(edit==8){mesh.triangles.clear();mesh.triangle_references.clear();}
        if(edit==9){mesh.triangle_references.resize(17);}
        if(edit==10) {
            mesh.triangles.insert(mesh.triangles.end(),base.triangles.begin(),base.triangles.begin()+63*3);
            mesh.triangle_references.insert(mesh.triangle_references.end(),base.triangle_references.begin(),base.triangle_references.begin()+63);
        }
        if(edit==11)for(auto& face:mesh.triangle_references)face={};
        const viewer::PickingIndex reused(mesh,dynamic,dynamic,&retained),fresh(mesh,dynamic,dynamic);
        for(int ray=0;ray<96;++ray) {
            const kernel::Vec3 origin=ray<48?kernel::Vec3{(ray%8-3.5)*2,(ray/8-2.5)*2,30}:
                kernel::Vec3{80,(ray%8-3.5)*1.5,double(ray%16)+.3};
            const kernel::Vec3 direction=ray<48?kernel::Vec3{.001*(ray%3),0,-1}:kernel::Vec3{-1,.001*(ray%3),0};
            require(reused.triangles(origin,direction)==fresh.triangles(origin,direction),"Reused face regions changed conservative triangle candidates");
            const auto expected=viewer::ordered_ray_candidates(mesh,origin,direction,true);
            const auto actual=viewer::ordered_ray_candidates(mesh,origin,direction,true,&reused);
            require(actual.size()==expected.size(),"Face regions lost an exact face candidate");
            for(std::size_t i=0;i<actual.size();++i)
                require(actual[i].triangle==expected[i].triangle&&actual[i].distance==expected[i].distance&&actual[i].reference==expected[i].reference,
                    "Face regions changed exact depth, occurrence identity or stable selection order");
            ++comparisons;
        }
        const auto infinite=std::numeric_limits<double>::infinity();
        require(reused.triangles({infinite,0,0},{0,0,1}).size()==mesh.triangles.size()/3,
            "Face-region nonfinite fallback omitted a triangle");
    }
    require(viewer::ordered_ray_candidates(base,{0,0,20},{0,0,-1},true,&retained).front().reference.owner_id=="back",
        "Face-region updates mutated a retained reader");
    std::cout<<"Face-region picking: "<<comparisons<<" exact comparisons; holes, curved/repeated faces, overlapping depth, edits and invalidation passed\n";
}

static void verify_adaptive_picking_sizes() {
    using namespace zima;
    kernel::ViewerMesh mesh;
    for(unsigned i=0;i<262145;++i) {
        const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(),{{double(i),0,1},{i+.8,0,1},{double(i),.8,1}});
        mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2});
        mesh.triangle_references.push_back({"source","face:"+std::to_string(i%4),"instance"});
    }
    const auto indices=mesh.triangles;
    const auto references=mesh.triangle_references;
    std::optional<viewer::PickingIndex> previous;
    std::size_t comparisons{};
    for(const std::size_t count:{65530u,131071u,131073u,262145u,131071u,65535u,0u,131073u}) {
        mesh.triangles.assign(indices.begin(),indices.begin()+3*count);
        mesh.triangle_references.assign(references.begin(),references.begin()+count);
        const viewer::PickingIndex fresh(mesh),reused(mesh,std::numeric_limits<std::size_t>::max(),
            std::numeric_limits<std::size_t>::max(),previous?&*previous:nullptr);
        for(double x:{.2,double(count)/2+.2,double(count)-.8})for(double slope:{0.,.01}) {
            const kernel::Vec3 origin{x,.2,3},direction{slope,0,-1};
            const auto expected=viewer::ordered_ray_candidates(mesh,origin,direction,true);
            require(viewer::ordered_ray_candidates(mesh,origin,direction,true,&fresh)==expected&&
                viewer::ordered_ray_candidates(mesh,origin,direction,true,&reused)==expected,
                "Adaptive picking changed exact candidates across size/hysteresis boundaries");
            ++comparisons;
        }
        previous=reused;
    }
    std::cout<<"Adaptive picking: "<<comparisons<<" exact comparisons across growing/shrinking cache bands passed\n";
}
