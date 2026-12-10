void verify_bend_downstream_tube_case(std::filesystem::path directory,double degrees) {
    kernel::OcctKernel kernel;workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","bend-downstream-tube"}});
    const auto id=live.active_document_id();auto* state=live.open_part(id);
    const auto tube=[&](bool reverse,const document::Placement& placement) {
        auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(0,0,40,10));
        static_cast<void>(sketch.add_rectangle(2,2,38,8));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.origin_centerline=true;
        feature.feature.sides[0].length=20;feature.feature.reversed_sides=reverse;
        feature.placement=placement;
        workspace::commit_profile(live,kernel,id,feature,workspace::ProfileEditMode::Create,sketch);
        return feature.id;
    };
    const auto first=tube(true,{});
    const auto vertex=[&](const std::string& owner,kernel::Vec3 expected) {
        const auto& vertices=state->session.calculated_boundaries().back().mesh.original_references.points;
        const auto found=std::ranges::find_if(vertices,[&](const auto& value) {
            return value.reference.owner_id==owner&&std::hypot(value.position.x-expected.x,value.position.y-expected.y,value.position.z-expected.z)<1e-7;
        });
        check(found!=vertices.end(),"Tube chain attachment vertex missing");
        return document::ConstructionReference{{},found->reference.owner_id,found->reference.semantic_key};
    };
    const auto start=vertex(first,{0,0,0});
    const auto bend_id=run(host,"bend.create",{{"width_mm",40.},{"radius_mm",20.},{"angle_degrees",degrees},
        {"thickness_mm",2.},{"thickness_override",true}}).data.at("container").get<std::string>();
    auto bend=*state->session.document().find_container(bend_id);bend.placement.references={start};
    static_cast<void>(workspace::commit_bend(live,kernel,id,bend,workspace::document_sketch(live,id,bend.bend.sketch_id)));
    const double angle=degrees*std::numbers::pi/180,s=std::sin(angle),c=std::cos(angle);
    const kernel::Vec3 end_point{0,22*(1-c),22*s};
    document::Placement end;end.rotation_x=end.absolute_rotation_x=-degrees;
    end.references={vertex(bend_id,end_point)};
    const auto last=tube(false,end);
    const auto authored=state->session.document();
    const auto result=[&]{return analyzed_body(kernel,state->session.calculated_boundaries().back());};
    const auto bounds=[&](const kernel::BodyResult& body,const std::string& owner) {
        std::array<double,6> box{1e100,1e100,1e100,-1e100,-1e100,-1e100};bool found=false;
        for(std::size_t i=0;i<body.mesh.triangle_references.size();++i) {
            const auto& ref=body.mesh.triangle_references.at(i);
            if(ref.owner_id!=owner&&ref.semantic_key.find("from:"+owner+":")==std::string::npos)continue;
            for(std::size_t corner=0;corner<3;++corner) {
                const auto index=body.mesh.triangles.at(3*i+corner);
                const auto p=body.mesh.vertices.at(index);const std::array<double,3> v{p.x,p.y,p.z};
                for(std::size_t j=0;j<3;++j){box[j]=std::min(box[j],v[j]);box[j+3]=std::max(box[j+3],v[j]);}found=true;
            }
        }
        check(found,"Tube chain lost attributed current faces");return box;
    };
    const auto equal_bounds=[&](const std::array<double,6>& a,const std::array<double,6>& b) {
        for(std::size_t j=0;j<6;++j)near(a[j],b[j]);
    };
    const auto exact_volume=[&](const kernel::BodyResult& body,double expected) {
        check(body.calculation_errors.empty(),"Tube chain calculation failed");
        const auto shape=kernel::read_calculated_body_shape(body);
        check(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Tube chain is not a valid exact solid");
        GProp_GProps properties;BRepGProp::VolumeProperties(shape,properties,1e-12);near(properties.Mass(),expected);
    };
    const auto original=result();check(original.calculation_errors.empty(),"Tube chain creation failed");
    exact_volume(original,2*3680+1680*angle);
    equal_bounds(bounds(original,first),{0,0,-20,40,10,0});
    equal_bounds(bounds(original,last),{0,end_point.y+std::min(0.,10*c),end_point.z-10*s+std::min(0.,20*c),
        40,end_point.y+std::max(0.,10*c)+20*s,end_point.z+std::max(0.,20*c)});
    const auto original_faces=faces(original,last);
    check(!original_faces.empty(),"Tube chain has no original native face identities");
    const auto identities=[](const kernel::BodyResult& body) {
        std::set<std::pair<std::string,std::string>> keys;
        for(const auto& reference:body.mesh.triangle_references)
            keys.emplace(reference.owner_id,reference.semantic_key);
        return keys;
    };
    run(host,"save");
    for(const double length:{20.,13.,31.}) {
        auto bend_edit=*state->session.document().find_container(bend_id);
        bend_edit.bend.k_factor_override=true;
        bend_edit.bend.k_factor=length==13?.35:length==31?.6:.5;
        static_cast<void>(workspace::commit_bend(live,kernel,id,bend_edit,
            workspace::document_sketch(live,id,bend_edit.bend.sketch_id)));
        const double allowance=angle*(20+2*bend_edit.bend.k_factor);
        auto feature=*state->session.document().find_container(last);
        feature.feature.sides[0].length=length;
        workspace::commit_profile(live,kernel,id,feature,workspace::ProfileEditMode::Replace,
            workspace::document_sketch(live,id,feature.feature.sketch_id));
        const auto folded=result();
        const double tube_volume=3680+184*length;
        exact_volume(folded,tube_volume+1680*angle);
        zima::test::ProfilePrism outer(40,10,length),inner(36,6,length);
        outer.translation={0,0,allowance};inner.translation={2,2,allowance};
        const auto expected_tube=kernel.evaluate_history({
            {"oracle-outer",static_cast<kernel::ExtrusionRequest>(outer)},
            {"oracle-hole",static_cast<kernel::ExtrusionRequest>(inner),kernel::BooleanOperation::Subtract}}).back();
        run(host,"unbend.create");
        const auto verify_unfolded=[&](const kernel::BodyResult& body) {
            for(const auto& [owner,message]:body.calculation_errors)std::cerr<<"Tube chain "<<owner<<": "<<message<<'\n';
            exact_volume(body,tube_volume+80*allowance);
            equal_bounds(bounds(body,first),{0,0,-20,40,10,0});
            equal_bounds(bounds(body,last),{0,0,allowance,40,10,allowance+length});
            BRepAlgoAPI_Common common(kernel::read_calculated_body_shape(body),kernel::read_calculated_body_shape(expected_tube));
            check(common.IsDone(),"Independent tube material intersection failed");
            GProp_GProps overlap;BRepGProp::VolumeProperties(common.Shape(),overlap,1e-12);
            near(overlap.Mass(),184*length);
            check(faces(body,last)==original_faces,"Unbend changed original tube face identity");
            const auto axis=std::ranges::find_if(body.mesh.axes,[&](const auto& value) {
                return value.reference.semantic_key.starts_with("sheet-state:from:"+last+":centerline:from:origin:");
            });
            check(axis!=body.mesh.axes.end(),"Unbend lost the current rigid tube axis");
            near(axis->point.x,0);near(axis->point.y,0);near(axis->point.z,allowance+length/2);
            near(axis->direction.x,0);near(axis->direction.y,0);near(axis->direction.z,1);
            std::set<std::string> endpoints;
            for(const auto& point:body.mesh.points) {
                const auto& key=point.reference.semantic_key;
                if(key.find("from:sheet-state:from:"+last+":centerline:from:origin:")==std::string::npos)continue;
                check(endpoints.insert(key).second,"Current tube endpoints share an identity");
                const bool finish=key.starts_with("profile:path-point:end:from:");
                const auto side=key.find("feature-side:");
                check(side!=std::string::npos,"Current tube endpoint lost its Feature Side ancestry");
                const bool forward=key.find(":end:",side)!=std::string::npos;
                near(point.position.x,0);near(point.position.y,0);
                near(point.position.z,allowance+(finish&&forward?length:0));
            }
            check(endpoints.size()==4,"Current tube endpoint count changed");
            check(*state->session.document().find_container(first)==*authored.find_container(first)&&
                *state->session.document().find_container(last)==feature,"Unbend rewrote authored tube placement");
        };
        verify_unfolded(result());
        const auto state_identities=identities(result());
        run(host,"undo");exact_volume(result(),tube_volume+1680*angle);
        run(host,"redo");verify_unfolded(result());
        run(host,"save");std::vector<kernel::BodyResult> saved_bodies;
        const auto saved=document::PartDocument::load(directory/"bend-downstream-tube.prtz",&saved_bodies);
        verify_unfolded(saved_bodies.back());
        check(identities(saved_bodies.back())==state_identities,"Native reopening changed current tube-chain face identity");
        check(*saved.find_container(last)==feature,"Native reopening changed tube attachment");
        kernel::OcctKernel cold_kernel;
        const auto cold=cold_kernel.evaluate_history(saved.kernel_operations()).back();
        verify_unfolded(cold);
        check(identities(cold)==state_identities,"Cold regeneration changed current tube-chain face identity");
        run(host,"regenerate");verify_unfolded(result());
        check(identities(result())==state_identities,"Warm regeneration changed current tube-chain face identity");
        run(host,"bend_back.create");
        exact_volume(result(),tube_volume+1680*angle);
        equal_bounds(bounds(result(),last),bounds(folded,last));
        check(faces(result(),last)==original_faces,"Bend Back changed original tube face identity");
        run(host,"save");
        const auto restored=document::PartDocument::load(directory/"bend-downstream-tube.prtz",&saved_bodies);
        exact_volume(saved_bodies.back(),tube_volume+1680*angle);
        kernel::OcctKernel restored_kernel;
        exact_volume(restored_kernel.evaluate_history(restored.kernel_operations()).back(),tube_volume+1680*angle);
        run(host,"undo");verify_unfolded(result());run(host,"undo");
    }
    run(host,"save");
    std::cout<<"Ordinary tube -> Bend -> ordinary tube at "<<degrees<<" degrees: three length edits, exact volume/bounds, identity, persistence, warm/cold regeneration and Undo/Redo passed\n";
}

void verify_bend_rigid_independent_branches(std::filesystem::path directory,double offset) {
    kernel::OcctKernel kernel;workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","rigid-independent-branches"}});
    const auto id=live.active_document_id();auto* state=live.open_part(id);
    std::array<std::string,2> parents,children;
    double allowance{};
    for(std::size_t i=0;i<2;++i) {
        parents[i]=run(host,"bend.create",{{"width_mm",40.},{"radius_mm",20.},{"angle_degrees",90.},
            {"thickness_mm",2.},{"thickness_override",true}}).data.at("container").get<std::string>();
        auto bend=*state->session.document().find_container(parents[i]);
        bend.placement.x=i*offset;
        static_cast<void>(workspace::commit_bend(live,kernel,id,bend,workspace::document_sketch(live,id,bend.bend.sketch_id)));
        allowance=std::numbers::pi/2*(20+2*bend.bend.k_factor);
        const auto& points=state->session.calculated_boundaries().back().mesh.original_references.points;
        const auto end=std::ranges::find_if(points,[&](const auto& p) {
            return p.reference.owner_id==parents[i]&&std::hypot(p.position.x-i*offset,p.position.y-22,p.position.z-22)<1e-7;
        });
        check(end!=points.end(),"Independent Bend endpoint missing");
        auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(0,0,40,10));static_cast<void>(sketch.add_rectangle(2,2,38,8));
        auto feature=i==0?document::PartDocument::create_feature_container(sketch.id):
            document::PartDocument::create_extrusion_container(sketch.id);
        children[i]=feature.id;
        if(i==0)feature.feature.sides[0].length=20;
        else feature.extrusion.length_forward=feature.extrusion.height=20;
        feature.placement.references={{end->reference.instance_path,end->reference.owner_id,end->reference.semantic_key}};
        feature.placement.rotation_x=feature.placement.absolute_rotation_x=-90;
        workspace::commit_profile(live,kernel,id,feature,workspace::ProfileEditMode::Create,sketch);
    }
    for(const auto& operation:state->session.document().kernel_operations())for(std::size_t i=0;i<2;++i)
        if(operation.owner_id==children[i])check(operation.sheet_material&&
            operation.sheet_material->parent_owner_id==parents[i]&&operation.sheet_material->branch_owner_id==parents[i],
            "Ordinary attachment forked or joined the wrong sheet branch");
    const auto verify=[&](const kernel::BodyResult& body,bool flat) {
        check(body.calculation_errors.empty(),"Independent rigid branch calculation failed");
        const auto shape=kernel::read_calculated_body_shape(body);
        check(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Independent rigid branch shape is invalid");
        std::size_t solids{};for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
        check(solids==2,"Rigid attachments merged or disconnected independent branches");
        GProp_GProps properties;BRepGProp::VolumeProperties(shape,properties,1e-12);
        near(properties.Mass(),2*(3680+(flat?80*allowance:840*std::numbers::pi)));
        for(const auto& owner:children) {
            check(!faces(body,owner).empty(),"Independent rigid branch lost its original face identities");
            check(std::ranges::any_of(body.mesh.triangle_references,[&](const auto& ref){return ref.sheet_owner==owner;}),
                "Independent rigid branch lost its current material attribution");
        }
    };
    verify(state->session.calculated_boundaries().back(),false);
    const auto jobs=kernel::parallel_sheet_branch_jobs.load();
    run(host,"unbend.create");verify(state->session.calculated_boundaries().back(),true);
    check(kernel::parallel_sheet_branch_jobs.load()>=jobs+2,"Rigid attachment Unbend bypassed independent parallel branches");
    run(host,"save");std::vector<kernel::BodyResult> bodies;
    const auto saved=document::PartDocument::load(directory/"rigid-independent-branches.prtz",&bodies);verify(bodies.back(),true);
    kernel::OcctKernel cold;verify(cold.evaluate_history(saved.kernel_operations()).back(),true);
    run(host,"undo");verify(state->session.calculated_boundaries().back(),false);
    run(host,"redo");verify(state->session.calculated_boundaries().back(),true);
    run(host,"bend_back.create");verify(state->session.calculated_boundaries().back(),false);
    std::cout<<"Independent rigid attachments at offset "<<offset<<": exact volume, two solids, owners, parallel jobs, persistence, cold regeneration and Undo/Redo passed\n";
}

void verify_bend_rigid_revolution(std::filesystem::path directory) {
    kernel::OcctKernel kernel;workspace::Workspace live;command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","bend-downstream-revolution"}});
    const auto id=live.active_document_id();auto* state=live.open_part(id);
    const auto bend_id=run(host,"bend.create",{{"width_mm",40.},{"radius_mm",20.},{"angle_degrees",90.},
        {"thickness_mm",2.},{"thickness_override",true}}).data.at("container").get<std::string>();
    const auto bend=*state->session.document().find_container(bend_id);
    const double allowance=std::numbers::pi/2*(20+2*bend.bend.k_factor);
    const auto& points=state->session.calculated_boundaries().back().mesh.original_references.points;
    const auto end=std::ranges::find_if(points,[&](const auto& p) {
        return p.reference.owner_id==bend_id&&std::hypot(p.position.x,p.position.y-22,p.position.z-22)<1e-7;
    });
    check(end!=points.end(),"Revolution carrier Bend endpoint missing");
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(0,2,40,4));
    const auto axis=sketch.add_segment(0,0,40,0);sketch.set_segment_centerline(axis,true);
    auto feature=document::PartDocument::create_revolution_container(sketch.id);
    feature.revolution.axis_segment_id=axis;feature.revolution.angle_degrees=360;
    feature.placement.references={{end->reference.instance_path,end->reference.owner_id,end->reference.semantic_key}};
    feature.placement.rotation_x=feature.placement.absolute_rotation_x=-90;
    workspace::commit_profile(live,kernel,id,feature,workspace::ProfileEditMode::Create,sketch);
    const auto authored=*state->session.document().find_container(feature.id);
    const auto result=[&]() -> const kernel::BodyResult& {return state->session.calculated_boundaries().back();};
    check(result().calculation_errors.empty(),"Attached Revolution creation failed");
    const auto original_faces=faces(result(),feature.id);
    check(!original_faces.empty(),"Attached Revolution has no native faces");
    // Independent analytic construction: a rectangular developed Bend plus an
    // annular cylinder along X. No material transition or source placement code.
    const gp_Ax2 frame(gp_Pnt(0,0,allowance),gp_Dir(1,0,0));
    const auto tube=BRepAlgoAPI_Cut(BRepPrimAPI_MakeCylinder(frame,4,40).Shape(),
        BRepPrimAPI_MakeCylinder(frame,2,40).Shape()).Shape();
    const auto expected=BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(gp_Pnt(0,0,0),40,2,allowance).Shape(),tube).Shape();
    check(BRepCheck_Analyzer(expected).IsValid(),"Revolution material oracle is invalid");
    GProp_GProps expected_volume;BRepGProp::VolumeProperties(expected,expected_volume,1e-12);
    const auto verify=[&](const kernel::BodyResult& body) {
        check(body.calculation_errors.empty(),"Attached Revolution Unbend failed");
        const auto shape=kernel::read_calculated_body_shape(body);
        check(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Unfolded Revolution is invalid");
        GProp_GProps volume;BRepGProp::VolumeProperties(shape,volume,1e-12);near(volume.Mass(),expected_volume.Mass());
        BRepAlgoAPI_Common common(shape,expected);check(common.IsDone(),"Revolution material intersection failed");
        GProp_GProps overlap;BRepGProp::VolumeProperties(common.Shape(),overlap,1e-12);near(overlap.Mass(),expected_volume.Mass());
        check(faces(body,feature.id)==original_faces,"Revolution lost its native face identities");
        check(*state->session.document().find_container(feature.id)==authored,"Unbend rewrote Revolution placement");
    };
    const auto folded=kernel::read_calculated_body_shape(result());GProp_GProps folded_volume;BRepGProp::VolumeProperties(folded,folded_volume,1e-12);
    run(host,"unbend.create");verify(result());run(host,"save");std::vector<kernel::BodyResult> bodies;
    const auto saved=document::PartDocument::load(directory/"bend-downstream-revolution.prtz",&bodies);verify(bodies.back());
    kernel::OcctKernel cold;verify(cold.evaluate_history(saved.kernel_operations()).back());
    run(host,"undo");check(result().calculation_errors.empty(),"Revolution Unbend Undo failed");
    run(host,"redo");verify(result());run(host,"bend_back.create");
    check(result().calculation_errors.empty(),"Revolution Bend Back failed");
    GProp_GProps restored;BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(result()),restored,1e-12);near(restored.Mass(),folded_volume.Mass());
    std::cout<<"Rigid Revolution: analytic material intersection, exact volume, original faces, persistence, cold calculation and Undo/Redo passed\n";
}

void verify_bend_downstream_tube(std::filesystem::path directory) {
    for(const double degrees:{45.,90.,135.}) {
        const auto current=directory/std::to_string(static_cast<int>(degrees));
        std::filesystem::create_directories(current);
        verify_bend_downstream_tube_case(current,degrees);
    }
    for(const double offset:{60.,40.,20.,0.}) {
        const auto current=directory/("branches-"+std::to_string(static_cast<int>(offset)));
        std::filesystem::create_directories(current);
        verify_bend_rigid_independent_branches(current,offset);
    }
    const auto revolved=directory/"revolution";std::filesystem::create_directories(revolved);
    verify_bend_rigid_revolution(revolved);
}
