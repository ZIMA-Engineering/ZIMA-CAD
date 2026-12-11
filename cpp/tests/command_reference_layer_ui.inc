// Compare command-owned references with native full publication, including
// transformed frames, repeated occurrence identities, zoom and retirement.
void command_reference_layer(QApplication& application) {
    viewer::MeshView view;view.resize(640,480);view.show();
    view.set_editing_origin_visible(true);
    view.set_selection_contract({viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,
        viewer::CandidateKind::Edge,viewer::CandidateKind::Plane});
    auto curve=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
    for(const auto p:{kernel::Vec3{10,0,0},kernel::Vec3{30,20,5},kernel::Vec3{50,-10,0}}) {
        auto child=document::create_owned_point(curve.id);child.origin=p;curve.curve_points.push_back(child);
    }
    document::PartDocument carrier;carrier.constructions.push_back(curve);
    auto plane=document::PartDocument::create_construction(document::ConstructionKind::Plane);
    plane.origin=plane.entity_origin={60,15,0};carrier.constructions.push_back(plane);
    const auto append=[](kernel::ViewerMesh& target,const kernel::ViewerMesh& extra) {
        const auto join=[](auto& target,const auto& extra) {
            const auto offset=static_cast<std::uint32_t>(target.vertices.size());
            target.vertices.insert(target.vertices.end(),extra.vertices.begin(),extra.vertices.end());
            for(const auto i:extra.triangles)target.triangles.push_back(offset+i);
            target.triangle_references.insert(target.triangle_references.end(),extra.triangle_references.begin(),extra.triangle_references.end());
            target.edges.insert(target.edges.end(),extra.edges.begin(),extra.edges.end());
            target.points.insert(target.points.end(),extra.points.begin(),extra.points.end());
            target.axes.insert(target.axes.end(),extra.axes.begin(),extra.axes.end());
        };
        join(target,extra);join(target.original_references,extra.original_references);
    };
    const auto tag=[](kernel::ViewerMesh mesh,const std::string& path) {
        const auto set=[&](auto& geometry) {
            for(auto& face:geometry.triangle_references)face.instance_path=path;
            for(auto& edge:geometry.edges)edge.reference.instance_path=path;
            for(auto& point:geometry.points)point.reference.instance_path=path;
            for(auto& axis:geometry.axes)axis.reference.instance_path=path;
        };
        set(mesh);set(mesh.original_references);return mesh;
    };
    using Identity=std::tuple<viewer::CandidateKind,std::string,std::string,std::string>;
    const auto sample=[&] {
        std::vector<std::vector<Identity>> result;
        for(int y=8;y<view.height();y+=16)for(int x=8;x<view.width();x+=16) {
            std::vector<Identity> at;
            // Native full publication can offer the same support through both
            // Display and OriginalReference. Compare distinct authored choices
            // in their first-offer order, not those redundant copies.
            for(const auto& hit:view.selection_candidates_at(QPointF(x,y))) {
                const Identity identity{hit.kind,hit.owner_id,hit.semantic_key,hit.instance_path};
                if(std::ranges::find(at,identity)==at.end())at.push_back(identity);
            }
            result.push_back(std::move(at));
        }
        return result;
    };
    std::set<viewer::CandidateKind> offered;
    std::size_t cases{},exact_curves{};
    for(const auto type:{document::Curve3DType::Polyline,document::Curve3DType::InterpolatingSpline,document::Curve3DType::Arc}) {
    carrier.constructions.front().curve_type=type;
    const auto packet=carrier.construction_viewer_mesh(curve.id);
    for(const bool rotated:{false,true})for(const std::string path:{"","outer/active"}) {
        const auto transform=[rotated](kernel::Vec3 p) {
            return rotated?kernel::Vec3{7+p.z,11+p.y,13-p.x}:p;
        };
        auto world=carrier;
        if(rotated)for(auto& object:world.constructions){object.origin=transform(object.origin);
            object.entity_origin=transform(object.entity_origin);object.rotation={0,90,0};}
        const auto expected_packet=tag(world.construction_viewer_mesh(curve.id),path);
        auto base=tag(packet,"outer/passive");
        // Keep a second exact occurrence in the immutable input, with the
        // same native owner IDs; references must not cross those paths.
        for(auto& p:base.original_references.points)p.position.y-=70;
        for(auto& p:base.points)p.position.y-=70;
        for(auto& e:base.edges)for(auto& p:e.points)p.y-=70;
        for(auto& e:base.original_references.edges)for(auto& p:e.points)p.y-=70;
        for(auto& p:base.original_references.vertices)p.y-=70;
        for(auto& a:base.axes)a.point.y-=70;
        for(auto& a:base.original_references.axes)a.point.y-=70;
        base.original_references.triangle_references.compact();
        for(const double scale:{100.,220.,60.}) {
            view.set_mesh(base,false);
            view.set_camera_frame({25,0,200},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,scale,45);
            view.set_transient_point_transform(transform);
            view.set_transient_context_mesh(packet);
            const auto publication=view.base_mesh_revision(),builds=view.reference_mesh_build_count();
            const auto base_points=view.mesh().original_references.points.size();
            require(view.set_command_reference_mesh(packet,path),"Native Curve packet rejected by command layer");
            require(view.mesh().original_references.triangle_references.indexed(),
                "Command layer expanded unchanged face records");
            application.processEvents();
            const auto layered=sample();
            for(const auto& hits:layered)for(const auto& hit:hits)if(std::get<3>(hit)==path)offered.insert(std::get<0>(hit));
            require(view.base_mesh_revision()==publication&&view.reference_mesh_build_count()==builds,
                "Command reference picking rebuilt the material reference index");
            require(std::ranges::any_of(view.mesh().original_references.triangle_references,[&](const auto& face){
                return face.owner_id==plane.entity_id&&face.semantic_key=="plane"&&face.instance_path==path&&
                    face.contour_surface&&face.contour_surface->kind==kernel::SurfaceGeometry::Kind::Plane;
            }),"Command layer lost the owned Sketch's exact datum Plane");
            const auto first=std::ranges::find_if(view.mesh().original_references.points,[&](const auto& p) {
                return p.reference.owner_id==curve.curve_points.front().container_origin.id&&p.reference.instance_path==path;
            });
            require(first!=view.mesh().original_references.points.end(),"Exact command Point missing");
            const auto expected=transform({10,0,0});
            require(std::hypot(first->position.x-expected.x,first->position.y-expected.y,first->position.z-expected.z)<1e-10,
                "Command Point frame lost exact world coordinates");
            for(const auto& edge:expected_packet.original_references.edges)if(edge.exact_spline) {
                const auto actual=std::ranges::find(view.mesh().original_references.edges,edge.reference,&kernel::ViewerEdge::reference);
                require(actual!=view.mesh().original_references.edges.end()&&actual->exact_spline.has_value(),"Command curve lost its exact native spline");
                const auto& a=*actual->exact_spline;const auto& b=*edge.exact_spline;
                require(a.degree==b.degree&&a.knots==b.knots&&a.weights==b.weights&&a.poles.size()==b.poles.size(),
                    "Command curve changed its analytical definition");
                for(std::size_t i=0;i<a.poles.size();++i)
                    require(std::hypot(a.poles[i].x-b.poles[i].x,a.poles[i].y-b.poles[i].y,a.poles[i].z-b.poles[i].z)<1e-10,
                        "Command curve spline pole differs from native placement");
                ++exact_curves;
            }
            view.set_transient_context_mesh({});
            require(view.mesh().original_references.triangle_references.indexed(),
                "Command reference retirement expanded material face records");
            require(view.mesh().original_references.vertices==base.original_references.vertices&&
                view.mesh().original_references.triangles==base.original_references.triangles&&
                view.mesh().original_references.edges.size()==base.original_references.edges.size()&&
                view.mesh().original_references.points.size()==base_points,
                "Command reference retirement changed its input packet");
            auto full=base;append(full,expected_packet);view.set_mesh(std::move(full),false);
            application.processEvents();const auto complete=sample();
            if(layered!=complete) {
                std::cerr<<"Command layer mismatch rotated="<<rotated<<" path="<<path<<" scale="<<scale<<'\n';
                for(std::size_t i=0;i<layered.size();++i)if(layered[i]!=complete[i]) {
                    std::cerr<<"Sample "<<i<<'\n';
                    for(const auto& hit:layered[i])std::cerr<<"layer "<<static_cast<int>(std::get<0>(hit))<<' '
                        <<std::get<1>(hit)<<' '<<std::get<2>(hit)<<' '<<std::get<3>(hit)<<'\n';
                    for(const auto& hit:complete[i])std::cerr<<"native "<<static_cast<int>(std::get<0>(hit))<<' '
                        <<std::get<1>(hit)<<' '<<std::get<2>(hit)<<' '<<std::get<3>(hit)<<'\n';
                    break;
                }
            }
            require(layered==complete,"Command reference identity/order differs from native full publication");
            ++cases;
        }
        view.set_mesh(base,false);view.set_transient_context_mesh(packet);
        require(view.set_command_reference_mesh(packet,path),"Source invalidation reference fixture missing");
        auto replacement=base;replacement.points.front().position.z+=17;
        replacement.original_references.points.front().position.z+=17;
        view.set_mesh(replacement,false);
        const auto refreshed=view.mesh().original_references.points;
        view.set_transient_context_mesh({});
        require(view.mesh().original_references.points.size()==refreshed.size()&&
            view.mesh().original_references.points.front().position==refreshed.front().position,
            "Retired command references restored stale source data");
    }
    }
    require(exact_curves>0,"Command reference comparison omitted analytical curve supports");
    for(const auto kind:{viewer::CandidateKind::Vertex,viewer::CandidateKind::Axis,viewer::CandidateKind::Edge,viewer::CandidateKind::Plane})
        require(offered.contains(kind),"Reference layer comparison omitted a supported kind");
    std::cout<<"Command reference layer: "<<cases<<" native frame/occurrence/zoom comparisons passed\n";
}
