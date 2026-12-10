// Real authored Helical Sweep endpoints, projected through the same command
// service as Sketcher Reference. No display tessellation defines the point.
void verify_helical_endpoint_references(const kernel::OcctKernel& engine) {
    for(bool rotated:{false,true})for(bool curve_only:{false,true}) {
        auto part=document::PartDocument::create_default();
        const auto body=part.body_history.create_body("Spring endpoint test");
        auto coil=test_support::sweep_fixture(document::FeatureKind::HelicalSweep);
        coil.helical.pitch=4;coil.helical.curve_only=curve_only;
        coil.placement.x=19;coil.placement.y=-7;coil.placement.z=31;
        coil.placement.rotation_y=coil.placement.absolute_rotation_y=coil.placement.rotation_offset_y=rotated?90:0;
        part.history.push_back(coil);part.insert_history_entry(document::PartHistoryKind::Feature,coil.id);
        auto holder=document::PartDocument::create_sketch_container();
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=holder.id;
        sketch.plane=sketcher::SketchPlane::XZ;sketch.refresh_default_frame();
        part.history.push_back(holder);part.insert_history_entry(document::PartHistoryKind::Feature,holder.id);
        part.sketches.push_back(sketch);part.resolve_constructions();
        auto boundaries=engine.evaluate_history(part.kernel_operations());
        require(!boundaries.empty()&&boundaries.back().calculation_errors.empty(),"Endpoint fixture failed");
        workspace::Workspace live;live.add_part(part,boundaries);
        auto* state=live.open_part(part.document_id);
        const auto initial_revision=state->session.revision();
        std::vector<std::string> keys;
        workspace::visit_original_references(live,part.document_id,[&](const auto& source,const auto&) {
            for(const auto& p:source.points)if(p.reference.owner_id==coil.id&&
                    (p.reference.semantic_key.starts_with("helical:axis-point:")||p.reference.semantic_key.starts_with("sweep:path-point:"))&&
                    std::ranges::find(keys,p.reference.semantic_key)==keys.end())keys.push_back(p.reference.semantic_key);
            return true;
        });
        require(keys.size()==4,"Coil did not expose both exact axis and wire endpoints");
        const auto calls=kernel::body_calculation_count.load();
        for(const auto& key:keys) {
            const auto reference=workspace::prepare_sketch_external_reference(live,part.document_id,sketch,
                sketcher::ExternalReferenceKind::Point,coil.id,key,{});
            require(!reference.broken&&reference.cached_points.size()==1,"Coil endpoint reference failed");
            sketch.add_external_reference(reference);
        }
        require(state->session.revision()==initial_revision&&kernel::body_calculation_count.load()==calls,
            "Inspecting coil endpoints modified or calculated the document");
        const auto end_ref=std::ranges::find_if(sketch.external_references,[](const auto& r){return r.source_semantic_key.starts_with("helical:axis-point:end:");});
        const auto ref_id=end_ref->id;
        const auto p=end_ref->cached_points.front();
        const auto segment=sketch.add_segment(p[0],p[1],p[0]+5,p[1]);
        static_cast<void>(sketch.add_external_point_segment_constraint(ref_id,segment,false));
        auto next=state->session.document();next.sketches.back()=sketch;
        state->session.commit(std::move(next),boundaries);
        const auto verify=[&](double length) {
            auto current=state->session.document().sketches.back();
            static_cast<void>(workspace::refresh_sketch_reference_snapshot(live,part.document_id,current));
            require(std::ranges::none_of(current.external_references,[](const auto& r){return r.broken;}),"Endpoint refresh broke source identity");
            const auto& ref=*std::ranges::find(current.external_references,ref_id,&sketcher::SketchExternalReference::id);
            const auto expected=current.local_point(rotated?kernel::Vec3{19+length,-7,31}:kernel::Vec3{19,-7,31+length});
            require(std::hypot(ref.cached_points.front()[0]-expected[0],ref.cached_points.front()[1]-expected[1])<1e-8,"Endpoint does not follow exact authored height");
            require(current.solve().status!=sketcher::SolveStatus::Conflicting,"Endpoint attachment solve failed");
            const auto& contact=*std::ranges::find_if(current.constraints,[&](const auto& c){return c.kind==sketcher::ConstraintKind::PointReference&&c.second_point_id==ref_id;});
            const auto* attached=current.find_point(contact.first_point_id);
            require(std::hypot(attached->x-expected[0],attached->y-expected[1])<1e-8,"Attached cut-profile point did not move with spring end");
        };
        verify(10);
        for(double length:{14.,7.,12.}) {
            auto edited=state->session.document();auto* feature=edited.find_container(coil.id);
            auto guide=sketcher::Sketch::from_serialized(feature->helical.sketches[1]);
            for(auto& point:guide.points)if(std::abs(point.y)>1e-8)point.y=length;
            feature->helical.sketches[1]=guide.serialized();edited.resolve_constructions();
            auto calculated=engine.evaluate_history(edited.kernel_operations());
            require(calculated.back().calculation_errors.empty(),"Edited coil failed");
            state->session.commit(std::move(edited),std::move(calculated));verify(length);
            require(state->session.undo()&&state->session.redo(),"Endpoint edit Undo/Redo failed");verify(length);
        }
        const auto dir=fs::path("build/verification/helical-endpoints-1209");fs::create_directories(dir);
        const auto file=dir/(std::string(rotated?"rotated":"axial")+(curve_only?"-curve.prtz":"-solid.prtz"));
        state->session.document().save(file,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened;auto loaded=document::PartDocument::load(file,&reopened);
        state->session=document::DocumentSession(std::move(loaded),std::move(reopened));verify(12);
        // Distinct points under one identity must still be rejected.
        auto conflict=boundaries.back().mesh.original_references;
        if(!conflict.points.empty()) {
            auto original=conflict.points.front();auto other=original;other.position.x+=1;conflict.points.push_back(other);
            auto ref=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
            ref.source_owner_id=original.reference.owner_id;ref.source_semantic_key=original.reference.semantic_key;
            bool rejected=false;try{workspace::populate_external_reference_cache(sketch,ref,conflict);}catch(const std::invalid_argument&){rejected=true;}
            require(rejected,"Conflicting persisted point identity was accepted");
        }
    }
    std::cout<<"Helical axis/wire endpoint references: solid/curve, two orientations, repeated source edits, attached point equations, Undo/Redo and native reopen passed\n";
}
