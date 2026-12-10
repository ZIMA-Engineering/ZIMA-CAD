void explicit_reference_detachment(const fs::path& dir) {
    kernel::OcctKernel kernel;test_support::ContextReferenceFixture fixture(kernel,dir);
    workspace::Workspace live;fixture.load(live);
    auto* target=live.open_part(fixture.target.document_id);
    const auto original=target->session.document().sketches.front();
    auto pending=original;
    std::vector<std::string> detached;
    for(const auto& reference:original.external_references)detached.push_back(reference.id);
    const auto offset=pending.add_offset(fixture.curve_id,.1,false);
    const auto pieces=pending.retain_curve_intervals(offset,{{.15,.85}});
    require(pieces.size()==1,"Retirement fixture did not retain one offset interval");
    const auto native_points=pending.points;const auto native_splines=pending.bsplines;
    const auto exact_before=pending.supporting_curve(pieces.front());
    pending.retire_external_references(detached);
    require(pending.external_references.empty(),"Explicit detachment retained external bindings");
    pending.refresh_curve_dependencies();pending.validate();
    require(pending.points==native_points&&pending.bsplines==native_splines&&
        pending.supporting_curve(pieces.front())==exact_before,"Retirement moved a projected, offset or trimmed curve");
    require(sketcher::Sketch::from_serialized(pending.serialized()).serialized()==pending.serialized(),
        "Retired exact geometry changed during native Sketch round trip");
    const auto source_before=live.open_part(fixture.source.document_id)->session.document().serialized();
    auto next=target->session.document();next.sketches.front()=pending;
    workspace::commit_part_document(live,fixture.target.document_id,std::move(next),{});
    require(live.open_assembly(fixture.inner.document_id)->session.document().dependencies.empty(),
        "Retirement left an Assembly dependency for the detached Part");
    const auto file=dir/"retired-reference.prtz";
    target->session.document().save(file,{});
    require(document::PartDocument::load(file).sketches.front().serialized()==pending.serialized(),
        "Retired geometry changed during native Part save/reopen");
    auto working=dir;command_host::Host host(live,kernel,working);
    run(host,"component.activate",{{"instance_path",fixture.target_path.encoded()}});
    run(host,"undo");
    require(target->session.document().sketches.front().serialized()==original.serialized()&&
        live.open_assembly(fixture.inner.document_id)->session.document().dependencies.size()==1,
        "Retirement Undo lost the original references or dependency");
    run(host,"redo");require(target->session.document().sketches.front().serialized()==pending.serialized(),
        "Retirement Redo changed the detached geometry");
    require(live.open_part(fixture.source.document_id)->session.document().serialized()==source_before,
        "Retirement modified the read-only source Part");

    auto invalid=target->session.document();invalid.sketches.front()=original;
    invalid.sketches.front().external_references.back().source_instance_path="missing";
    const auto invalid_before=target->session.document().serialized();
    const auto revision=target->session.revision();bool rejected{};
    try{workspace::commit_part_document(live,fixture.target.document_id,std::move(invalid),{});}
    catch(const std::exception&){rejected=true;}
    require(rejected&&target->session.document().serialized()==invalid_before&&target->session.revision()==revision&&
        live.open_assembly(fixture.inner.document_id)->session.document().dependencies.empty(),
        "An invalid new occurrence reference partially changed the Part or dependency summary");
    std::cout<<"Explicit Sketch detachment: exact projected/offset/trimmed geometry, atomic invalid-source rejection, native persistence and Undo/Redo passed\n";
}

void persistent_reference_batch(const fs::path& dir) {
    for(bool skeleton:{false,true}) {
        kernel::OcctKernel kernel;test_support::ContextReferenceFixture fixture(kernel,dir,skeleton);
        const auto projected=fixture.target.sketches.front();
        auto empty=sketcher::Sketch::create_default();empty.id=projected.id;empty.owner_container_id=projected.owner_container_id;
        fixture.target.sketches={empty};fixture.inner.dependencies.clear();
        workspace::Workspace live;fixture.load(live);auto working=dir;command_host::Host host(live,kernel,working);
        run(host,"component.activate",{{"instance_path",fixture.target_path.encoded()}});
        const Json reference={{"command","sketch.reference.create"},{"arguments",{{"kind","edge"},{"owner",fixture.edge.reference.owner_id},
            {"key",fixture.edge.reference.semantic_key},{"instance_path",fixture.source_path.encoded()},{"profile",true}}}};
        auto arguments=reference.at("arguments");arguments["sketch"]=empty.id;
        const auto source_before=live.open_part(fixture.source.document_id)->session.document().serialized();
        const auto bare=run(host,"sketch.reference.create",arguments);
        const auto first_revision=live.open_part(fixture.target.document_id)->session.revision();
        require(workspace::document_sketch(live,fixture.target.document_id,empty.id).external_references.size()==3&&
            live.open_assembly(fixture.inner.document_id)->session.document().dependencies.size()==1,
            "A direct reference command did not persist its ordinary/Skeleton binding and dependency");
        run(host,"undo");
        require(workspace::document_sketch(live,fixture.target.document_id,empty.id).serialized()==empty.serialized()&&
            live.open_assembly(fixture.inner.document_id)->session.document().dependencies.empty(),
            "Direct reference Undo retained a binding or dependency");
        const auto created=run(host,"sketch.edit",{{"sketch",empty.id},{"operations",Json::array({reference,
            Json{{"command","sketch.point.create"},{"arguments",{{"position",{80,90}}}}}})}}).data;
        const auto current=[&]{return workspace::document_sketch(live,fixture.target.document_id,empty.id);};
        const auto result=current();
        require(created.at("changed")==true&&created.at("body_calculated")==false&&
            live.open_part(fixture.target.document_id)->session.revision()==first_revision+1,"Sketch batch did not produce exactly one reference finalization transaction");
        require(result.external_references.size()==3,"Sketch batch lost its source reference or endpoints");
        const auto actual=result.supporting_curve(created.at("results").at(0).at("geometry").get<std::string>());
        const auto expected=projected.supporting_curve(fixture.curve_id);
        require(actual.degree==expected.degree&&actual.knots==expected.knots&&actual.weights.size()==expected.weights.size()&&actual.poles.size()==expected.poles.size(),
            "Atomic Sketch batch changed rational curve structure");
        // The independent fixture applies a simplified 90-degree transform.
        // The command composes the nested 3D frames and recovers the native
        // analytic arc; its reconstructed angle/weights may differ by ulps.
        double error{},weight_error{},equation_error{};
        for(std::size_t i=0;i<actual.poles.size();++i)error=std::max(error,std::hypot(actual.poles[i].x-expected.poles[i].x,
            actual.poles[i].y-expected.poles[i].y,actual.poles[i].z-expected.poles[i].z));
        for(std::size_t i=0;i<actual.weights.size();++i)weight_error=std::max(weight_error,std::abs(actual.weights[i]-expected.weights[i]));
        for(unsigned i=0;i<=40;++i) {
            const auto p=kernel::bspline_value(actual,i/40.);
            equation_error=std::max(equation_error,std::abs(std::hypot(p.x-8,p.y-17)-1));
            require(p.x<=8+1e-10&&p.y>=17-1e-10&&std::abs(p.z)<1e-10,"Projected curve changed its plane or quadrant");
        }
        std::cout<<"Atomic Sketch independent errors: poles="<<error<<" mm, weights="<<weight_error<<", circle="<<equation_error<<" mm\n";
        require(error<1e-10&&weight_error<1e-14&&equation_error<1e-10,"Atomic Sketch batch changed the exact projected rational curve");
        require(live.open_assembly(fixture.inner.document_id)->session.document().dependencies.size()==1u,"Atomic Sketch batch published an incorrect dependency");
        const auto committed=result.serialized();run(host,"undo");require(current().serialized()==empty.serialized(),"Batch Undo retained partial geometry");
        run(host,"redo");require(current().serialized()==committed,"Batch Redo changed finalized geometry");
        auto invalid=reference;invalid["arguments"]["key"]="unavailable-native-edge";
        const auto revision=live.open_part(fixture.target.document_id)->session.revision();
        const auto rejected=host.execute({{"command","sketch.edit"},{"arguments",{{"sketch",empty.id},{"operations",Json::array({
            Json{{"command","sketch.point.create"},{"arguments",{{"position",{80,90}}}}},invalid})}}}});
        require(!rejected.ok&&rejected.data.at("operation_index")==1&&current().serialized()==committed&&
            live.open_part(fixture.target.document_id)->session.revision()==revision,"A rejected batch committed its earlier operation");
        const auto point=*result.find_point(created.at("results").at(1).at("point").get<std::string>());
        const auto unchanged=run(host,"sketch.edit",{{"sketch",empty.id},{"operations",Json::array({
            Json{{"command","sketch.point.fixed"},{"arguments",{{"point",point.id},{"fixed",point.fixed}}}}})}}).data;
        require(unchanged.at("changed")==false&&current().serialized()==committed&&
            live.open_part(fixture.target.document_id)->session.revision()==revision,"Unchanged Sketch batch created a transaction");
        run(host,"save");require(document::PartDocument::load(dir/"context-target.prtz").sketches.front().serialized()==committed,
            "Native save/reopen changed the finalized Sketch batch");
        const auto point_source=projected.external_references[1];
        const auto added_point=run(host,"sketch.reference.create",{{"sketch",empty.id},{"kind","point"},
            {"owner",point_source.source_owner_id},{"key",point_source.source_semantic_key},
            {"instance_path",point_source.source_instance_path}}).data;
        const auto old_id=added_point.at("reference").get<std::string>();
        const auto& points=fixture.calculated.back().mesh.original_references.points;
        const auto replacement=std::ranges::find_if(points,[&](const auto& candidate) {
            return candidate.reference.owner_id!=point_source.source_owner_id||candidate.reference.semantic_key!=point_source.source_semantic_key;
        });
        require(replacement!=points.end(),"Reference replacement fixture has no second exact point");
        const auto stored=current().serialized();
        const auto revision_before=live.open_part(fixture.target.document_id)->session.revision();
        run(host,"sketch.reference.replace",{{"sketch",empty.id},{"reference",old_id},
            {"kind","point"},{"owner",replacement->reference.owner_id},{"key",replacement->reference.semantic_key},
            {"instance_path",point_source.source_instance_path}});
        const auto replaced=current();
        const auto found=std::ranges::find(replaced.external_references,old_id,&sketcher::SketchExternalReference::id);
        require(found!=replaced.external_references.end()&&found->kind==sketcher::ExternalReferenceKind::Point&&
            found->source_owner_id==replacement->reference.owner_id&&found->source_semantic_key==replacement->reference.semantic_key&&
            found->source_document_id==fixture.source.document_id&&found->source_instance_path==fixture.source_path.encoded()&&
            live.open_part(fixture.target.document_id)->session.revision()==revision_before+1,
            "Reference replacement lost its identity or exact source occurrence");
        run(host,"undo");require(current().serialized()==stored,"Reference replacement Undo lost the preceding geometry");
        require(live.open_part(fixture.source.document_id)->session.document().serialized()==source_before,
            "Reference creation, replacement or Undo edited the read-only source");
    }
    std::cout<<"Atomic Sketch reference batches: ordinary/Skeleton sources, exact rational geometry, dependencies, unchanged/failing operations, save/reopen and Undo/Redo passed\n";
}

void persistent_owned_reference_batches(const fs::path& dir) {
    for(bool skeleton:{false,true}) {
        kernel::OcctKernel kernel;test_support::ContextReferenceFixture fixture(kernel,dir,skeleton);
        auto empty=sketcher::Sketch::create_default();empty.id=fixture.sketch_id;
        empty.owner_container_id=fixture.target.sketches.front().owner_container_id;
        fixture.target.sketches={empty};fixture.inner.dependencies.clear();
        workspace::Workspace live;fixture.load(live);auto working=dir;command_host::Host host(live,kernel,working);
        run(host,"component.activate",{{"instance_path",fixture.target_path.encoded()}});
        const std::array<std::array<double,2>,4> corners{{{-1,-1},{1,-1},{1,1},{-1,1}}};
        for(unsigned i=0;i<4;++i)run(host,"sketch.segment.create",{{"sketch",empty.id},{"first",corners[i]},
            {"second",corners[(i+1)%4]},{"snap_mm",.000001}});
        const auto feature=run(host,"feature.create",{{"sketch",empty.id},
            {"parameters",test::feature_profile_parameters(4,false)}}).data.at("container").get<std::string>();
        std::string owner=feature,sketch_id=empty.id,command="feature.sketch.edit",argument="container";
        // Sections deliberately require the displayed document itself; do not
        // bypass that ownership rule to manufacture a cross-Part test case.
        const auto before_section=live.open_part(fixture.target.document_id)->session.document().serialized();
        const auto section_revision=live.open_part(fixture.target.document_id)->session.revision();
        const auto section=host.execute({{"command","section.create"},{"arguments",{{"path_mm",Json::array({Json::array({-20,0}),Json::array({20,0})})}}}});
        require(!section.ok&&section.code=="unsupported_context"&&
            live.open_part(fixture.target.document_id)->session.document().serialized()==before_section&&
            live.open_part(fixture.target.document_id)->session.revision()==section_revision,
            "Section creation bypassed the displayed-document contract or changed an activated Part");
        const auto current=[&]{return workspace::document_sketch(live,fixture.target.document_id,sketch_id);};
        const auto original=current();const auto point=original.points.front();
        const auto source_before=live.open_part(fixture.source.document_id)->session.document().serialized();
        const Json helper={{"command","sketch.reference.create"},{"arguments",{{"kind","edge"},
            {"owner",fixture.edge.reference.owner_id},{"key",fixture.edge.reference.semantic_key},
            {"instance_path",fixture.source_path.encoded()}}}};
        const auto revision=live.open_part(fixture.target.document_id)->session.revision();
        const auto move=[&](double x){return Json{{"command","sketch.point.move"},
            {"arguments",{{"point",point.id},{"position",{x,point.y}}}}};};
        const auto first=run(host,command,{{argument,owner},{"operations",Json::array({helper,move(point.x-1)})}}).data;
        require(first.at("changed")==true&&
            live.open_part(fixture.target.document_id)->session.revision()==revision+1,
            "Owned reference batch did not finalize in one transaction");
        require(current().external_references.size()==3&&
            live.open_assembly(fixture.inner.document_id)->session.document().dependencies.size()==1,
            "Owned batch lost an ordinary/Skeleton binding or its dependency");
        for(unsigned step=1;step<=3;++step) {
            if(step>1)run(host,command,{{argument,owner},{"operations",Json::array({move(point.x-step)})}});
            const auto edited=current();const auto* p=edited.find_point(point.id);
            require(p&&std::abs(p->x-(point.x-step))<1e-10&&std::abs(p->y-point.y)<1e-10&&
                edited.segments.size()==original.segments.size(),"Owned batch failed successive native point edits");
            // A 2 by 2 rectangle becomes a trapezoid when its first
            // corner moves left; its area is 4 + step, extrusion is 4.
            const auto volume=test::measured_volume(kernel,live.open_part(fixture.target.document_id)->session.calculated_boundaries().back());
            require(std::abs(volume-4*(4+step))<1e-8,"Owned profile references changed the independent solid-volume equation");
        }
        const auto committed=current().serialized();run(host,"undo");
        require(std::abs(current().find_point(point.id)->x-(point.x-2))<1e-10,"Owned batch Undo lost point identity");
        run(host,"redo");require(current().serialized()==committed,"Owned batch Redo changed reference or curve identity");
        run(host,"save");const auto reopened=document::PartDocument::load(dir/fixture.target_name);
        const auto& saved=reopened.sketches.front();
        require(saved.serialized()==committed&&live.open_part(fixture.source.document_id)->session.document().serialized()==source_before,
            "Owned batch save/reopen changed the Sketch or edited its read-only source");
    }
    std::cout<<"Owned profile reference batches: ordinary/Skeleton bindings, three edits, independent volume, save/reopen and Undo/Redo passed; activated-Part Section creation rejected atomically\n";
}
