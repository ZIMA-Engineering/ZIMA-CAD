void verify_bend_width_controls() {
    std::size_t edits=0,drags=0;
    for(auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ,sketcher::SketchPlane::YZ})
        for(bool lock_first:{false,true})for(bool lock_last:{false,true})for(bool reverse_order:{false,true}) {
        const bool locked=lock_first||lock_last;
        auto sketch=sketcher::Sketch::create_default();sketch.plane=plane;
        document::initialize_bend_start_profile(sketch,40);
        if(reverse_order)std::ranges::reverse(sketch.dimensions);
        for(auto& dimension:sketch.dimensions)dimension.locked=dimension.id.ends_with(":first")?lock_first:lock_last;
        const auto first=sketch.segments.front().first_point_id,last=sketch.segments.front().second_point_id;
        const auto verify=[&](double side1,double side2) {
            near(sketch.find_point(first)->x,-side2);near(sketch.find_point(last)->x,side1);
            near(sketch.find_point(first)->y,0);near(sketch.find_point(last)->y,0);
            const auto state=document::bend_width_state(sketch);check(state.has_value(),"Missing native Bend width state");
            near(state->sides[0],side1);near(state->sides[1],side2);
            const auto restored=sketcher::Sketch::from_serialized(sketch.serialized());
            check(restored.serialized()==sketch.serialized(),"Bend width Sketch round trip changed identity or metadata");
            auto feature=document::PartDocument::create_sketch_container();
            feature.feature_kind=document::FeatureKind::Bend;feature.bend.sketch_id=sketch.id;
            feature.bend.thickness_override=true;feature.bend.thickness=2;feature.bend.radius=5;
            feature.bend.radius_follows_thickness=false;feature.bend.angle_degrees=90;
            auto owned=sketch;owned.owner_container_id=feature.id;
            document::prepare_bend_sketches(feature,owned,{});
            const auto end=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[1]);
            near(end.find_point(end.id+":reference:first")->x,-side2);
            near(end.find_point(end.id+":reference:last")->x,side1);
        };
        for(auto values:std::array<std::array<double,2>,6>{{{20,7},{25,-2},{-3,20},{0.,10},{-0.,10},{12,0}}}) {
            const auto prior=document::bend_width_state(sketch)->sides;
            if(values[0]+prior[1]>=.001) {
                check(document::set_bend_width(sketch,0,values[0]),"First Bend width edit rejected");verify(values[0],prior[1]);
                check(document::set_bend_width(sketch,1,values[1]),"Second Bend width edit rejected");
            } else {
                check(document::set_bend_width(sketch,1,values[1]),"Second Bend width edit rejected");verify(prior[0],values[1]);
                check(document::set_bend_width(sketch,0,values[0]),"First Bend width edit rejected");
            }
            verify(values[0],values[1]);edits+=2;
        }
        for(bool last_side:{false,true})for(double step:{1.,-2.,3.}) {
            const auto prior=document::bend_width_state(sketch)->sides;
            const auto point=last_side?last:first;
            const auto before=sketch.serialized();
            const double target=sketch.find_point(point)->x+step;
            const bool moved=sketch.move_point(point,target,0);++drags;
            if(last_side?lock_last:lock_first)
                check(!moved&&sketch.serialized()==before,"Locked independent Bend endpoint moved");
            else {
                check(moved,"Unlocked independent Bend endpoint did not move");
                verify(last_side?target:prior[0],last_side?prior[1]:-target);
            }
        }
        check(document::set_bend_width_symmetric(sketch,true),"Cannot enable native Bend symmetry");
        const auto symmetry=std::ranges::find(sketch.constraints,sketcher::ConstraintKind::Symmetric,&sketcher::SketchConstraint::kind)->id;
        for(double width:{17.,8.,31.}) {
            check(document::set_bend_width(sketch,0,width),"Cannot edit symmetric Bend width");
            verify(width,width);++edits;
            const auto before=sketch.serialized();
            check(!document::set_bend_width(sketch,1,2),"Derived symmetric side became independently editable");
            check(!document::set_bend_width(sketch,0,-1),"Bend width reversed the start-profile branch");
            check(sketch.serialized()==before,"Rejected Bend width changed native data");
            check(std::ranges::find(sketch.constraints,symmetry,&sketcher::SketchConstraint::id)!=sketch.constraints.end(),"Bend width lost native symmetry identity");
        }
        for(double target:{32.,30.,33.}) {
            const auto before=sketch.serialized();
            const bool moved=sketch.move_point(last,target,0);++drags;
            if(locked)check(!moved&&sketch.serialized()==before,"Locked symmetric Bend escaped its dimensions");
            else {check(moved,"Unlocked symmetric Bend cannot be dragged");verify(target,target);}
        }
        const auto prior=document::bend_width_state(sketch)->sides;
        check(document::set_bend_width_symmetric(sketch,false),"Cannot restore independent Bend widths");
        verify(prior[0],prior[1]);
        check(document::set_bend_width(sketch,1,4),"Second Bend side remains constrained after disabling symmetry");verify(prior[0],4);
        auto& reference=*std::ranges::find(sketch.dimensions,sketch.id+":position:first",&sketcher::SketchDimension::id);
        reference.driving=false;reference.locked=false;
        const auto before=sketch.serialized();
        check(!document::set_bend_width(sketch,1,9)&&!document::set_bend_width_symmetric(sketch,true),"Reference-only width gained a driving constraint");
        check(sketch.serialized()==before,"Read-only width edit changed the profile");
        reference.first_point_id="external-support";
        check(!document::bend_width_state(sketch),"External attachment was offered general-placement widths");
    }
    std::cout<<"Bend widths: "<<edits<<" numeric edits and "<<drags<<" successive drags; native symmetry, signed sides, read-only/locked guards and dependent end profiles passed\n";
}

void verify_bend_width_material(std::filesystem::path directory) {
    kernel::OcctKernel kernel;workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","bend-width-material"}});
    const auto owner=run(host,"bend.create",{{"width_mm",40.},{"radius_mm",5.},{"angle_degrees",90.},{"thickness_mm",2.},{"thickness_override",true}}).data.at("container").get<std::string>();
    const auto id=live.active_document_id();auto* state=live.open_part(id);
    const auto source_faces=faces(state->session.calculated_boundaries().back(),owner);
    check(!source_faces.empty(),"Bend width material has no stable faces");
    const auto exact_volume=[&](const kernel::BodyResult& body,double expected) {
        check(body.calculation_errors.empty(),"Bend width material calculation failed");
        const auto shape=kernel::read_calculated_body_shape(body);
        check(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Bend width produced an invalid exact shape");
        GProp_GProps properties;BRepGProp::VolumeProperties(shape,properties,1e-12);
        near(properties.Mass(),expected);
    };
    const auto check_result=[&](double width) {
        const auto& body=state->session.calculated_boundaries().back();
        exact_volume(body,6*std::numbers::pi*width);
        check(faces(body,owner)==source_faces,"Bend width changed face ancestry");
    };
    for(const auto widths:std::array<std::array<double,3>,5>{{{27,9,0},{18,18,1},{31,31,1},{25,-2,0},{-3,20,0}}}) {
        const auto feature=*state->session.document().find_container(owner);
        const auto prior=workspace::document_sketch(live,id,feature.bend.sketch_id);
        auto sketch=prior;
        check(document::set_bend_width_symmetric(sketch,false),"Cannot decouple material width");
        // Set Side 2 first so the final signed interval also has a valid intermediate state.
        check(document::set_bend_width(sketch,1,widths[1])&&document::set_bend_width(sketch,0,widths[0]),"Cannot edit material width");
        check(document::set_bend_width_symmetric(sketch,widths[2]!=0),"Cannot couple material width");
        check(workspace::commit_bend(live,kernel,id,feature,sketch),"Bend width did not commit");
        const double width=widths[0]+widths[1];check_result(width);
        const auto stored=workspace::document_sketch(live,id,feature.bend.sketch_id);
        const auto revision=state->session.revision();
        const auto shape=state->session.calculated_boundaries().back().kernel_shape;
        check(!workspace::commit_bend(live,kernel,id,*state->session.document().find_container(owner),stored)&&
            state->session.revision()==revision&&state->session.calculated_boundaries().back().kernel_shape==shape,
            "Unchanged Bend width recalculated or created an Undo transaction");
        run(host,"undo");
        check(workspace::document_sketch(live,id,feature.bend.sketch_id).serialized()==prior.serialized(),"Bend width Undo changed native constraints");
        run(host,"redo");check_result(width);
        run(host,"save");std::vector<kernel::BodyResult> saved_bodies;
        const auto saved=document::PartDocument::load(directory/"bend-width-material.prtz",&saved_bodies);
        check(saved.sketches.front().serialized()==stored.serialized(),"Bend width save/reopen changed native constraints");
        exact_volume(saved_bodies.back(),6*std::numbers::pi*width);
        kernel::OcctKernel cold_kernel;
        const auto cold=cold_kernel.evaluate_history(saved.kernel_operations());
        exact_volume(cold.back(),6*std::numbers::pi*width);
        check(faces(cold.back(),owner)==source_faces,"Cold Bend width regeneration changed face ancestry");
        run(host,"regenerate");check_result(width);
        const auto& parameters=state->session.document().find_container(owner)->bend;
        const double allowance=std::numbers::pi/2*(5+parameters.k_factor*2);
        run(host,"unbend.create");exact_volume(state->session.calculated_boundaries().back(),width*2*allowance);
        run(host,"bend_back.create");exact_volume(state->session.calculated_boundaries().back(),6*std::numbers::pi*width);
        run(host,"undo");run(host,"undo");check_result(width);
    }
    std::cout<<"Five Bend width material cases: independent BRep volume, stable faces, unchanged OK, persistence, cold/warm regeneration, Undo/Redo and allowance-based Unbend/Bend Back passed\n";
}
