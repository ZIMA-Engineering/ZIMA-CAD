void body_vertex_end_targets(const kernel::OcctKernel& kernel,fs::path directory) {
    unsigned count=0;
    for(bool separate_body:{false,true})for(bool reverse:{false,true})for(const std::string extent:{"one_side","symmetric","two_sides"})for(double correction:{0.,1.,-1.}) {
        Fixture f(kernel,directory);f.run("new",{{"type","part"},{"name","native-point-end-"+std::to_string(count++)}});
        const auto stop=[&](double x,double length,bool reversed) {
            document::FeatureParameters parameters;parameters.sides[0].length=length;
            Json placement=Json::object();if(reversed)placement["placement"]={{"rotation_x",180}};
            return f.create_feature(f.rectangle(x,0,2,2),parameters,placement).at("container").get<std::string>();
        };
        const auto source=stop(20,7,reverse);
        const auto source_body=f.doc().body_history.active_body_id();
        const auto vertex=[&](const std::string& owner,double z) {
            const auto& points=f.part().session.calculated_boundaries().back().mesh.original_references.points;
            const auto found=std::ranges::find_if(points,[&](const auto& point) {
                return point.reference.owner_id==owner&&std::abs(point.position.z-z)<1e-8;
            });
            require(found!=points.end(),"Native vertex was not exposed as an original point");
            document::ExtrusionParameters::EndTarget target;target.kind=document::EndTargetKind::Point;
            target.reference={found->reference.owner_id,found->reference.semantic_key,found->reference.instance_path};
            target.fallback_origin={999,999,999};return target;
        };
        const auto upper=vertex(source,reverse?-7.:7.);
        document::FeatureParameters parameters;parameters.symmetric=extent=="symmetric";
        parameters.sides[0].extrusion_extent=document::EndCondition::UpTo;
        parameters.sides[0].targets={upper};parameters.sides[0].up_to.length_correction=correction;
        if(extent=="two_sides") {
            const auto lower_source=stop(30,3,!reverse);
            parameters.sides[1].operation=document::FeatureSideOperation::Extrusion;
            parameters.sides[1].extrusion_extent=document::EndCondition::UpTo;
            parameters.sides[1].targets={vertex(lower_source,reverse?3.:-3.)};
        }
        if(separate_body)f.run("body.create",{{"name","Native vertex consumer"}});
        const auto sketch=f.sketch();f.run("sketch.circle.create",{{"sketch",sketch},{"center",{0,0}},{"radius_mm",2}});
        Json placement=Json::object();if(reverse)placement["placement"]={{"rotation_x",180}};
        const auto feature=f.create_feature(sketch,parameters,placement).at("container").get<std::string>();
        const auto expected=[&](double length) {
            const double back=extent=="symmetric"?length+correction:extent=="two_sides"?3.:0.;
            return 4*length+(extent=="two_sides"?12.:0.)+4*std::numbers::pi*(length+correction+back);
        };
        const auto verify=[&](double length) {
            require(f.part().session.calculated_boundaries().back().calculation_errors.empty(),"Native-point feature became unresolved");
            near(f.volume(),expected(length));
            const auto& target=f.doc().find_container(feature)->feature.sides[0].targets.front();
            require(target.kind==document::EndTargetKind::Point&&target.reference==upper.reference,"Native-point definition changed identity");
            if(!separate_body) {
                const auto rollback=f.part().session.rollback_boundary(feature);
                require(rollback&&rollback->input_body&&!rollback->input_body->kernel_shape.empty()&&
                    !rollback->input_body->mesh.triangles.empty(),"Native-point editor input was deferred until opening Properties");
            }
        };
        verify(7.);double previous_length=7.;
        if(separate_body)f.run("body.activate",{{"body",source_body}});
        for(double length:{9.,6.,8.}) {
            f.set_feature(source,[&](auto& p){p["sides"][0]["length"]=length;});verify(length);
            f.run("undo");verify(previous_length);f.run("redo");verify(length);
            f.run("regenerate");verify(length);previous_length=length;
        }
        if(separate_body)f.run("body.activate",{{"body",f.doc().body_owner_for_object(feature)->scope.id}});
        // Corrected limits use the established ordered-kernel validation;
        // simple limits reject missing entries during target preparation.
        f.reject_feature(feature,[](auto& p){p["sides"][0]["targets"][0]["key"]="missing-native-vertex";},
            correction==0?"missing_reference":"profile_rejected");
        f.run("save");std::vector<kernel::BodyResult> cached;
        auto reopened=document::PartDocument::load(f.directory/(f.doc().name+".prtz"),&cached);
        near(exact_volume(kernel,cached.back()),expected(8.));
        require(reopened.find_container(feature)->feature.sides[0].targets.front().reference==upper.reference,
            "Native save/reopen changed the selected body vertex");
        kernel::OcctKernel cold;
        const auto rebuilt=workspace::calculate_part_with_resolved_references(cold,reopened);
        require(rebuilt.back().calculation_errors.empty(),"Native-point feature failed cold regeneration");
        near(exact_volume(cold,rebuilt.back()),expected(8.));
    }
    std::cout<<"Native body-point end targets: "<<count<<" same/cross-Body direction/extent/correction combinations, source edits, exact volume, Undo/Redo and native cold reopen passed\n";
}
