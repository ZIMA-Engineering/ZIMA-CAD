void verify_assembly_tangent_mates() {
    using namespace zima;
    using namespace assembly;
    kernel::OcctKernel kernel;
    const auto plane_body=kernel.evaluate_history({{"tangent-plane",test::ProfilePrism{40,50,6},kernel::BooleanOperation::Add}}).back();
    const auto sphere_body=[&](double radius) {
        kernel::RevolutionRequest request;request.surface_result=true;
        request.axis_point={3,5,7};request.axis_direction={0,1,0};request.profile_region_id="sphere-region";
        request.outer_profile=kernel::ExtrusionRequest::CurvedProfile{{kernel::ExtrusionRequest::ArcCurve{
            {3,5-radius,7},{3+radius,5,7},{3,5+radius,7}}}};
        request.outer_edge_source_ids={"meridian"};request.outer_vertex_source_ids={"south"};request.open_profile_end_id="north";
        return kernel.evaluate_history({{"tangent-sphere",request}}).back();
    };
    const auto sphere=sphere_body(10),larger_sphere=sphere_body(17);
    const auto cylinder_body=[&](double radius) {
        kernel::ExtrusionRequest request;
        request.outer_profile=kernel::ExtrusionRequest::CircleProfile{{3,5,7},radius};
        request.direction={0,0,30};request.profile_region_id="cylinder-region";
        request.outer_edge_source_ids={"circle"};request.outer_vertex_source_ids={"seam"};
        return kernel.evaluate_history({{"tangent-cylinder",request}}).back();
    };
    const auto cylinder=cylinder_body(10),larger_cylinder=cylinder_body(17);
    const auto support_ref=[](const PartOccurrence& item,kernel::SurfaceGeometry::Kind kind) {
        for(const auto& face:item.calculated_source->mesh.original_references.triangle_references) {
            const auto surface=face.surface?face.surface:face.contour_surface;
            if(surface && surface->kind==kind)return MateReference{
                kind==kernel::SurfaceGeometry::Kind::Sphere?MateReferenceKind::SphereFace:kind==kernel::SurfaceGeometry::Kind::Cylinder?MateReferenceKind::CylinderFace:MateReferenceKind::Face,
                InstancePath{}.child(item.occurrence_id),face.owner_id,face.semantic_key};
        }
        throw std::runtime_error("Tangent fixture has no exact surface");
    };
    const auto equation=[](const AssemblyDocument& doc,const ComponentPlacementReference& row) {
        const bool moving_round=is_round_surface_reference(row.component_reference.kind);
        const auto& round=moving_round?row.component_reference:row.target_reference;
        const auto sphere=doc.resolve_sphere(round);const auto cylinder=doc.resolve_cylinder(round);
        const bool cylindrical=round.kind==MateReferenceKind::CylinderFace;
        const auto plane=doc.resolve_plane(moving_round?row.target_reference:row.component_reference);
        require((cylindrical?cylinder.status:sphere.status)==MateStatus::Valid && plane.status==MateStatus::Valid,"Tangent exact supports failed to resolve");
        const auto& c=cylindrical?cylinder.axis.point:sphere.center;const double radius=cylindrical?cylinder.radius:sphere.radius;
        const auto& p=plane.plane.point;const auto& n=plane.plane.normal;
        if(cylindrical) {
            const auto& d=cylinder.axis.direction;
            require(std::abs(d.x*n.x+d.y*n.y+d.z*n.z)<1e-9,"Cylinder axis is not parallel to the tangent plane");
        }
        const double signed_distance=(c.x-p.x)*n.x+(c.y-p.y)*n.y+(c.z-p.z)*n.z;
        require(std::abs(signed_distance-(row.flip?-radius:radius))<1e-7,"Tangency distance or contact side failed");
        // The independently constructed contact lies in the support plane and
        // exactly one radius from the centre; no display sample participates.
        const kernel::Vec3 contact{c.x-signed_distance*n.x,c.y-signed_distance*n.y,c.z-signed_distance*n.z};
        require(std::abs((contact.x-p.x)*n.x+(contact.y-p.y)*n.y+(contact.z-p.z)*n.z)<1e-7 &&
            std::abs(std::hypot(c.x-contact.x,c.y-contact.y,c.z-contact.z )-radius)<1e-7,"Contact equation failed");
    };
    int poses{};const auto begin=std::chrono::steady_clock::now();
    for(bool cylindrical:{false,true})for(bool moving_round:{false,true})for(bool flip:{false,true})for(int orientation=0;orientation<3;++orientation) {
        auto doc=AssemblyDocument::create_default();
        auto ball=AssemblyDocument::create_part_occurrence("Ball","tangent-ball-source",{},cylindrical?cylinder:sphere);
        auto plane=AssemblyDocument::create_part_occurrence("Plane","tangent-plane-source",{},plane_body);
        ball.placement={23,-31,47,orientation*13.,orientation*-17.,orientation*9.};
        plane.placement={-11,19,-7,orientation*-21.,orientation*11.,orientation*27.};
        const auto ball_ref=support_ref(ball,cylindrical?kernel::SurfaceGeometry::Kind::Cylinder:kernel::SurfaceGeometry::Kind::Sphere);
        const auto plane_ref=support_ref(plane,kernel::SurfaceGeometry::Kind::Plane);
        auto moving=moving_round?ball:plane,fixed=moving_round?plane:ball;fixed.grounded=true;
        ComponentPlacementReference row{MateKind::Tangent,moving_round?ball_ref:plane_ref,moving_round?plane_ref:ball_ref,0,flip};
        row.offset_locked=true;moving.placement_references={row};doc.components={fixed,moving};
        for(int edit=0;edit<6;++edit) {
            auto& current=doc.components[1];current.placement_references[0].flip=(edit%2)?!flip:flip;
            doc.components[0].placement.x+=2.5;doc.components[0].placement.rotation_z+=3;
            if(edit==2)doc.components[moving_round?1:0].calculated_source=cylindrical?larger_cylinder:larger_sphere;
            if(edit==4)doc.components[moving_round?1:0].calculated_source=cylindrical?cylinder:sphere;
            const auto target_pose=doc.components[0].placement;
            doc.calculate_placement_references();equation(doc,current.placement_references[0]);++poses;
            require(doc.remaining_degrees_of_freedom(current.occurrence_id)==(cylindrical?4:5),"Tangent mate has the wrong freedom count");
            require(doc.components[0].placement==target_pose,"Tangent solve moved its fixed target");
            const auto settled=current.placement;doc.calculate_placement_references();
            require(current.placement==settled,"Unchanged tangent solve altered the pose");
            auto restored=AssemblyDocument::from_serialized(doc.serialized());restored.hydrate_sources({},fixture_sources(doc));
            require(restored.components[1].placement_references==current.placement_references,"Tangency lost native identity or side");
            restored.calculate_placement_references();equation(restored,restored.components[1].placement_references[0]);
            AssemblySession session(doc);auto changed=doc;changed.components[1].placement_references[0].flip=!current.placement_references[0].flip;
            changed.calculate_placement_references();session.commit(changed);
            require(session.undo() && session.document().components[1].placement==settled,"Tangency Undo lost pose");
            require(session.redo() && session.document().components[1].placement==changed.components[1].placement,"Tangency Redo lost pose");
            equation(session.document(),session.document().components[1].placement_references[0]);
        }
        // Arbitrary visualization samples cannot define the exact contact.
        auto distorted=doc;
        for(auto& component:distorted.components) {
            auto body=component.calculated_source.get();
            for(auto& vertex:body.mesh.original_references.vertices)vertex={vertex.x*123+17,vertex.y*7-99,vertex.z*vertex.z+33};
            component.calculated_source=std::move(body);
        }
        distorted.calculate_placement_references();
        require(distorted.components[1].placement==doc.components[1].placement,"Tangency depends on tessellation");
        equation(distorted,distorted.components[1].placement_references[0]);
        auto broken=doc;broken.components[1].placement_references[0].target_reference.semantic_key="deleted-support";
        const auto retained=broken.components[1].placement;broken.calculate_placement_references();
        require(broken.components[1].placement==retained,"Missing tangent reference moved the component");
        auto reopened=AssemblyDocument::from_serialized(broken.serialized());reopened.hydrate_sources({},fixture_sources(broken));
        reopened.calculate_placement_references();require(reopened.components[1].placement==retained,"Reopened missing tangency lost its frame");
        reopened.components[1].placement_references=doc.components[1].placement_references;
        reopened.calculate_placement_references();equation(reopened,reopened.components[1].placement_references[0]);
        auto conflict=doc;auto opposite=conflict.components[1].placement_references[0];opposite.id=kernel::make_stable_id();opposite.flip=!opposite.flip;
        conflict.components[1].placement_references.push_back(opposite);bool rejected=false;
        try{conflict.calculate_placement_references();}catch(const std::runtime_error&){rejected=true;}
        require(rejected && conflict.components[1].placement==retained,"Conflicting contacts were accepted or partially committed");
        for(int invalid=0;invalid<3;++invalid) {
            auto bad=doc;auto& row=bad.components[1].placement_references[0];
            if(invalid==0)row.offset=1;else if(invalid==1)row.lower_limit=0;else row.target_reference.kind=row.component_reference.kind;
            rejected=false;try{static_cast<void>(bad.serialized());}catch(const std::runtime_error&){rejected=true;}
            require(rejected,"Invalid tangent definition was serialized");
        }
    }
    std::cout<<"Sphere/cylinder-plane tangency: "<<poses<<" edited poses; both orders/sides, four/five DOF, exact geometry, source changes, conflicts, persistence and Undo/Redo passed in "
        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<" s\n";
}
