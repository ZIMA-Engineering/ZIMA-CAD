void verify_assembly_sketch_inputs(const zima::kernel::BodyResult& input) {
    using namespace zima;
    using assembly::AssemblyDocument;
    auto packet=input;
    packet.mesh.original_references.points.push_back({{3,7,11},{"support","point"}});
    packet.mesh.original_references.axes.push_back({{3,7,11},{0,0,1},40,{"support","axis"}});
    auto inner=AssemblyDocument::create_default();
    auto leaf=AssemblyDocument::create_part_occurrence("Leaf","sketch-input-leaf",{},packet);
    leaf.placement={4,5,6,0,0,90};inner.components.push_back(leaf);
    auto root=AssemblyDocument::create_default();
    auto nested=AssemblyDocument::create_assembly_occurrence("Nested",inner.document_id,{},inner);
    nested.placement={-2,7,9,90,0,0};root.components.push_back(nested);
    nested.occurrence_id="second-sketch-input";nested.placement.x+=100;root.components.push_back(nested);
    auto direct=leaf;direct.occurrence_id="direct-sketch-input";direct.placement={17,-9,23,21,32,-14};root.components.push_back(direct);
    root.synchronize_history();
    // Independent full-packet oracle: the pre-optimization native resolver.
    const auto full=[](const AssemblyDocument& source) {
        auto expected=source;
        auto carrier=document::PartDocument::create_default();carrier.document_id=source.document_id;
        carrier.constructions=source.constructions;carrier.history=source.sketch_containers;
        for(const auto& sketch:source.sketches)if(source.find_sketch_container(sketch.owner_container_id))carrier.sketches.push_back(sketch);
        auto material=source;material.constructions.clear();
        carrier.resolve_constructions(material.build_drawing_scene().original_references);
        expected.constructions=std::move(carrier.constructions);expected.sketch_containers=std::move(carrier.history);
        for(auto& sketch:carrier.sketches)*std::ranges::find(expected.sketches,sketch.id,&sketcher::Sketch::id)=std::move(sketch);
        return expected;
    };
    const auto equivalent=[&](AssemblyDocument& value) {
        const auto expected=full(value);const auto components=value.components;
        value.resolve_constructions();
        require(value.serialized()==expected.serialized(),"Selected Sketch inputs differ from complete native solve");
        for(std::size_t i=0;i<components.size();++i)
            require(value.components[i].calculated_source.shares_with(components[i].calculated_source),"Sketch solve replaced source geometry");
    };
    {
        auto deferred=root;int flattenings=0;
        for(auto& component:deferred.components)if(component.source_kind==assembly::ComponentSourceKind::Assembly) {
            auto source=component.calculated_source.get();
            const auto topology=kernel::viewer_mesh_topology(source.mesh);
            component.calculated_source=kernel::BodySnapshot::composed_scene(source,[source,&flattenings]{++flattenings;return source.mesh;},topology,
                inner.origin_viewer_mesh().original_references);
        }
        auto sketch=sketcher::Sketch::create_default();auto owner=document::PartDocument::create_sketch_container();
        sketch.owner_container_id=owner.id;
        owner.placement.references={{{assembly::InstancePath{}.child(deferred.components.front().occurrence_id).child(leaf.occurrence_id).encoded()},"support","point"}};
        deferred.insert_sketch(sketch,owner);deferred.resolve_constructions();
        require(flattenings==0&&deferred.find_sketch_container(owner.id)->placement.reference_valid,
            "First reference after a descendant edit flattened intermediate Assembly material");
    }
    {
        auto source=inner;
        auto point=AssemblyDocument::create_construction(document::ConstructionKind::Point);point.origin={17,23,31};
        source.constructions.push_back(point);source.synchronize_history();source.resolve_constructions();
        auto authored=source.construction_viewer_mesh();
        require(!authored.original_references.points.empty(),"Assembly-owned source Point has no native references");
        const auto reference=authored.original_references.points.front().reference;
        auto local=source.origin_viewer_mesh();document::append_component_mesh(local,authored);
        auto occurrence=AssemblyDocument::create_assembly_occurrence("Owned source",source.document_id,{},source);
        auto packet=occurrence.calculated_source.get();int flattenings=0;
        occurrence.calculated_source=kernel::BodySnapshot::composed_scene(packet,[packet,&flattenings]{++flattenings;return packet.mesh;},
            kernel::viewer_mesh_topology(packet.mesh),std::move(local.original_references));
        auto target=AssemblyDocument::create_default();target.components.push_back(occurrence);
        auto sketch=sketcher::Sketch::create_default();auto owner=document::PartDocument::create_sketch_container();sketch.owner_container_id=owner.id;
        owner.placement.references={{assembly::InstancePath{}.child(occurrence.occurrence_id).encoded(),reference.owner_id,reference.semantic_key}};
        target.insert_sketch(sketch,owner);target.resolve_constructions();
        require(flattenings==0&&target.find_sketch_container(owner.id)->placement.reference_valid,
            "Assembly-owned reference flattened unrelated component material");
        equivalent(target);
    }
    const auto face=std::ranges::find_if(packet.mesh.original_references.triangle_references,[](const auto& face) {
        return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
    });
    require(face!=packet.mesh.original_references.triangle_references.end(),"Sketch input fixture has no exact plane");
    require(!packet.mesh.original_references.edges.empty(),"Sketch input fixture has no edge");
    const auto midpoint_edge=std::ranges::find_if(packet.mesh.original_references.edges,[](const auto& edge){return kernel::edge_midpoint(edge).has_value();});
    require(midpoint_edge!=packet.mesh.original_references.edges.end(),"Sketch input fixture has no exact midpoint edge");
    std::size_t cases{};
    for(std::size_t occurrence=0;occurrence<root.components.size();++occurrence)for(int kind=0;kind<5;++kind) {
        auto document=root;
        auto path=assembly::InstancePath{}.child(document.components[occurrence].occurrence_id);
        if(occurrence<2)path=path.child(leaf.occurrence_id);
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_segment(0,0,10,5));
        auto owner=document::PartDocument::create_sketch_container();sketch.owner_container_id=owner.id;
        document::ConstructionReference reference{path.encoded(),"support",kind==1?"point":"axis"};
        if(kind==0) {reference.owner_id=face->owner_id;reference.semantic_key=face->semantic_key;reference.offset=7.;}
        if(kind==3) {reference.owner_id=packet.mesh.original_references.edges.front().reference.owner_id;reference.semantic_key=packet.mesh.original_references.edges.front().reference.semantic_key;}
        if(kind==4) {const auto midpoint=kernel::edge_midpoint_reference(midpoint_edge->reference);reference.owner_id=midpoint.owner_id;reference.semantic_key=midpoint.semantic_key;}
        owner.placement.references={reference};document.insert_sketch(sketch,owner);
        {
            auto deferred=document;int flattenings=0;
            for(auto& component:deferred.components)if(component.source_kind==assembly::ComponentSourceKind::Assembly) {
                auto native=component.calculated_source.get();
                component.calculated_source=kernel::BodySnapshot::composed_scene(native,[native,&flattenings] {
                    ++flattenings;return native.mesh;
                },kernel::viewer_mesh_topology(native.mesh),inner.origin_viewer_mesh().original_references);
            }
            // Exercise the first real solve before the complete-scene oracle
            // materializes anything. All five support kinds must use their
            // selected exact source, including repeated rotated occurrences.
            deferred.resolve_constructions();
            require(flattenings==0&&deferred.find_sketch_container(owner.id)->placement.reference_valid,
                "Selected exact Sketch support flattened unrelated Assembly material");
            equivalent(deferred);
        }
        for(const double move:{0.,19.,-7.}) {
            document.components[occurrence].placement.y=7+move;equivalent(document);
            require(document.find_sketch_container(owner.id)->placement.reference_valid,"Exact selected Sketch support was lost");
        }
        const auto valid=document;
        const auto geometry=document.build_drawing_scene().original_references;
        const auto placed=document.find_sketch_container(owner.id)->placement;
        if(kind==0) {
            const auto support=std::ranges::find_if(geometry.triangle_references,[&](const auto& f) {
                return f.instance_path==reference.instance_path&&f.owner_id==reference.owner_id&&f.semantic_key==reference.semantic_key;
            });
            require(support!=geometry.triangle_references.end()&&support->surface,"Resolved Sketch plane missing");
            const auto& s=*support->surface;const double side=s.reversed?-1.:1.;
            require(std::abs(side*((placed.x-s.origin.x)*s.axis.x+(placed.y-s.origin.y)*s.axis.y+(placed.z-s.origin.z)*s.axis.z)-7.)<1e-8,
                "Selected Sketch origin violates exact plane offset equation");
        }
        if(kind==1) {
            const auto p=std::ranges::find_if(geometry.points,[&](const auto& p){return p.reference.owner_id=="support"&&p.reference.semantic_key=="point"&&p.reference.instance_path==path.encoded();});
            require(p!=geometry.points.end()&&std::hypot(placed.x-p->position.x,placed.y-p->position.y,placed.z-p->position.z)<1e-8,
                "Selected Sketch origin differs from exact native point");
        }
        const auto frame=placed;
        document.find_sketch_container(owner.id)->placement.references.front().semantic_key="missing-support";equivalent(document);
        const auto& lost=document.find_sketch_container(owner.id)->placement;
        require(!lost.reference_valid&&lost.x==frame.x&&lost.y==frame.y&&lost.z==frame.z&&
            lost.rotation_x==frame.rotation_x&&lost.rotation_y==frame.rotation_y&&lost.rotation_z==frame.rotation_z,"Missing support lost the last valid Sketch frame");
        document=valid;document.find_sketch_container(owner.id)->placement.references.front().instance_path="invalid-path";equivalent(document);
        require(!document.find_sketch_container(owner.id)->placement.reference_valid,"Malformed occurrence retained a valid Sketch support");
        document=valid;document.components[occurrence].visible=false;equivalent(document);
        require(!document.find_sketch_container(owner.id)->placement.reference_valid,"Hidden component remained a Sketch support");
        document=valid;document.components[occurrence].suppressed=true;equivalent(document);
        require(!document.find_sketch_container(owner.id)->placement.reference_valid,"Suppressed component remained a Sketch support");
        document=valid;equivalent(document);
        assembly::AssemblySession session(root);session.commit(document);
        require(session.undo()&&session.document().sketches.empty()&&session.redo(),"Referenced Sketch Undo/Redo failed");
        auto restored=session.document();equivalent(restored);
        const auto file=std::filesystem::temp_directory_path()/"zima-assembly-sketch-selected-inputs.asmz";
        document.save(file);auto reopened=AssemblyDocument::load(file,fixture_sources(document));std::filesystem::remove(file);
        equivalent(reopened);require(reopened.find_sketch_container(owner.id)->placement==placed,"Reopened selected Sketch placement changed");
        ++cases;
    }
    std::cout<<"Assembly Sketch selected inputs: "<<cases<<" repeated/nested/direct face, point, axis, edge and midpoint cases, full native oracle, source edits/loss, persistence and Undo/Redo passed\n";
    std::size_t construction_cases{};
    for(const auto kind:{document::ConstructionKind::Point,document::ConstructionKind::Axis,
            document::ConstructionKind::Plane,document::ConstructionKind::Curve3D}) {
        auto document=root;
        const auto path=assembly::InstancePath{}.child(nested.occurrence_id).child(leaf.occurrence_id).encoded();
        auto object=document::PartDocument::create_construction(kind);
        object.references={{path,face->owner_id,face->semantic_key}};object.references.front().offset=2.;
        if(kind==document::ConstructionKind::Curve3D) {
            object.curve_points={document::create_owned_point(object.id),document::create_owned_point(object.id)};
            object.curve_points[0].references={{path,"support","point"}};
            object.curve_points[1].origin={17,23,31};
        }
        document.constructions.push_back(object);document.synchronize_history();
        for(const double move:{0.,19.,-7.}) {
            document.components[1].placement.y=7+move;equivalent(document);
            require(document.constructions.front().reference_valid,"Selected construction support was lost");
        }
        const auto valid=document;
        if(kind==document::ConstructionKind::Axis) {
            document.constructions.front().axis_ends[0].up_to=true;
            document.constructions.front().axis_ends[0].target={path,face->owner_id,face->semantic_key};
            equivalent(document);
        }
        document=valid;
        auto changed=document.components[1].calculated_source.get();
        for(auto& point:changed.mesh.original_references.points)if(point.reference.owner_id=="support")point.position.x+=13;
        document.components[1].calculated_source=std::move(changed);equivalent(document);
        document=valid;document.constructions.front().references.front().semantic_key="missing-support";equivalent(document);
        require(!document.constructions.front().reference_valid,"Construction retained a missing support");
        document=valid;document.components[1].suppressed=true;equivalent(document);
        require(!document.constructions.front().reference_valid,"Construction retained a suppressed support");
        document=valid;
        assembly::AssemblySession session(root);session.commit(document);
        require(session.undo()&&session.document().constructions.empty()&&session.redo(),"Construction Undo/Redo failed");
        auto restored=session.document();equivalent(restored);
        const auto file=std::filesystem::temp_directory_path()/"zima-assembly-construction-selected-inputs.asmz";
        document.save(file);auto reopened=AssemblyDocument::load(file,fixture_sources(document));std::filesystem::remove(file);
        equivalent(reopened);require(reopened.constructions==valid.constructions,"Reopened selected construction changed");
        ++construction_cases;
    }
    std::cout<<"Assembly selected construction inputs: "<<construction_cases<<" Point/Axis/Plane/Curve cases, nested Point and Axis end inputs, source replacement, loss, reopen and Undo/Redo passed\n";
}
