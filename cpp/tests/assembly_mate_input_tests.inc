void verify_assembly_mate_input_preparation(const zima::kernel::BodyResult& material) {
    using namespace zima;
    using namespace assembly;
    auto inner=AssemblyDocument::create_default();
    auto leaf=AssemblyDocument::create_part_occurrence("Leaf","mate-input-leaf",{},material);
    leaf.placement={7,-11,19,23,-31,17};inner.components.push_back(leaf);
    auto group=AssemblyDocument::create_assembly_occurrence("Group",inner.document_id,{},inner,{},true);
    group.placement={43,29,-17,-12,28,37};group.grounded=true;
    auto moving=AssemblyDocument::create_part_occurrence("Moving","mate-input-moving",{},material);
    moving.placement={-21,13,39,11,-7,31};
    auto root=AssemblyDocument::create_default();root.components={group,moving};
    const auto face=std::ranges::find_if(material.mesh.original_references.triangle_references,[](const auto& value) {
        return value.surface&&value.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
    });
    require(face!=material.mesh.original_references.triangle_references.end(),"Mate input fixture lacks a plane");
    const MateReference from{MateReferenceKind::Face,InstancePath{}.child(moving.occurrence_id),
        moving.source_document_id+":origin","origin:plane:xy"};
    const MateReference to{MateReferenceKind::Face,InstancePath{}.child(group.occurrence_id).child(leaf.occurrence_id),
        face->owner_id,face->semantic_key};
    // Independent full-scene analytic oracle, before any selective preparation.
    const auto full_plane=[](const auto& document,const auto& reference) {
        const auto mesh=document.build_drawing_scene();
        const auto& faces=mesh.original_references.triangle_references;
        const auto found=std::ranges::find_if(faces,[&](const auto& face) {
            return face.owner_id==reference.owner_id&&face.semantic_key==reference.semantic_key&&
                face.instance_path==reference.instance_path.encoded();
        });
        require(found!=faces.end(),"Full mate oracle lacks its face");
        const auto support=found->surface?found->surface:found->contour_surface;
        require(support&&support->kind==kernel::SurfaceGeometry::Kind::Plane,"Full mate oracle lacks its plane");
        const auto scale=(support->reversed?-1.:1.)/std::hypot(support->axis.x,support->axis.y,support->axis.z);
        return PlaneResolution{MateStatus::Valid,{support->origin,
            {support->axis.x*scale,support->axis.y*scale,support->axis.z*scale}}};
    };
    const auto full_source=full_plane(root,from),full_target=full_plane(root,to);
    const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto delta=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto near=[&](kernel::Vec3 a,kernel::Vec3 b){const auto d=delta(a,b);return std::hypot(d.x,d.y,d.z)<1e-7;};
    int flattened=0;
    const auto defer=[&] {
        const auto& original=group.calculated_source;
        return kernel::BodySnapshot::composed_scene(original.scene_independent_data(),[inner,&flattened] {
            ++flattened;return inner.build_scene();
        },original.scene_topology(),*original.composed_scene_local_references());
    };
    for(bool flip:{false,true}) {
        auto candidate=root;candidate.components.front().calculated_source=defer();
        auto& current=candidate.components.back();
        ComponentPlacementReference row{MateKind::PlaneCoincident,from,to,3.75,flip};
        current.placement_references={row};
        const kernel::Vec3 pivot{current.placement.x,current.placement.y,current.placement.z};
        const auto expected=dot(delta(pivot,full_target.plane.point),full_target.plane.normal)+
            (flip?-1.:1.)*dot(delta(full_source.plane.point,pivot),full_source.plane.normal);
        const auto measured=candidate.measure_placement_reference(row);
        require(measured&&std::abs(*measured-expected)<1e-10,"Selected native mate measurement differs from full analytic support");
        const auto queried=candidate.resolve_plane(to);
        require(queried.status==MateStatus::Valid&&near(queried.plane.point,full_target.plane.point)&&
            near(queried.plane.normal,full_target.plane.normal),"Selective single-plane query differs from complete scene");
        candidate.calculate_placement_references();
        require(candidate.remaining_degrees_of_freedom(current.occurrence_id)==3,"Selected planar mate changed freedom count");
        const auto drag=candidate.component_drag_translation(current.occurrence_id,{3,5,7});
        require(std::abs(dot(drag,full_target.plane.normal))<1e-7,"Constrained drag escaped its exact plane");
        require(flattened==0,"Mate input flattened an unrelated complete nested material scene");
        // Full geometry is inspected only after measuring the preparation count.
        const auto solved_source=full_plane(candidate,from),solved_target=full_plane(candidate,to);
        const auto target_normal=solved_target.plane.normal;
        const kernel::Vec3 directed{target_normal.x*(flip?-1.:1.),target_normal.y*(flip?-1.:1.),target_normal.z*(flip?-1.:1.)};
        require(near(solved_source.plane.normal,directed)&&
            std::abs(dot(delta(solved_source.plane.point,solved_target.plane.point),target_normal)-row.offset)<1e-7,
            "Selective mate preparation changed exact plane distance or side");
        flattened=0;
    }
    // Changes to the target occurrence are consumed on the next operation;
    // no retained support or solution from the previous call may survive.
    auto changed=root;changed.components.front().placement.x+=16;
    auto& current=changed.components.back();
    current.placement_references={{MateKind::PlaneCoincident,from,to,2,false}};
    changed.calculate_placement_references();
    const auto a=full_plane(changed,from),b=full_plane(changed,to);
    require(std::abs(dot(delta(a.plane.point,b.plane.point),b.plane.normal)-2)<1e-7,
        "Changed target placement reused stale mate geometry");
}
