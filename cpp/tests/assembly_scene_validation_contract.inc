// Characterize the common scene/serialization preflight before optimizing its
// unused display work. Invalid input must never reach modeling confirmation.
void verify_assembly_scene_validation() {
    using namespace zima;
    auto base=assembly::AssemblyDocument::create_default();
    kernel::BodyResult body;
    body.mesh.vertices={{0,0,0},{1,0,0},{0,1,0}};body.mesh.triangles={0,1,2};
    body.mesh.triangle_references.push_back({"source","face"});
    body.mesh.original_references.vertices=body.mesh.vertices;
    body.mesh.original_references.triangles=body.mesh.triangles;
    body.mesh.original_references.triangle_references=body.mesh.triangle_references;
    for(int i=0;i<2;++i)base.components.push_back(assembly::AssemblyDocument::create_part_occurrence("Source","source",{},body));
    base.synchronize_history();
    std::size_t cases{};
    nlohmann::json outcomes=nlohmann::json::array();
    const auto verify=[&](const auto& candidate,bool scene_valid,bool saved_valid,const char* expected_error="") {
        for(const bool serialize:{false,true}) {
            std::string error;
            try {if(serialize)static_cast<void>(candidate.serialized());else static_cast<void>(candidate.build_scene());}
            catch(const std::exception& failure){error=failure.what();}
            if(!serialize) {
                std::string input_error;
                try {assembly::validate_scene_input(candidate);}
                catch(const std::exception& failure){input_error=failure.what();}
                require(input_error==error,"Assembly input validation differs from the ordinary complete scene");
            }
            if(error.empty()!=(serialize?saved_valid:scene_valid))
                throw std::runtime_error("Assembly scene preflight case "+std::to_string(cases)+
                    (serialize?" serialization: ":" scene: ")+error);
            // Serialization validates history metadata before it reaches the
            // scene, so malformed data can have a different first diagnosis.
            if(!serialize&&!error.empty()&&*expected_error&&error!=expected_error)
                throw std::runtime_error("Assembly preflight error case "+std::to_string(cases)+
                    (serialize?" serialization: ":" scene: ")+error+"; expected: "+expected_error);
            outcomes.push_back({{"case",cases},{"serialization",serialize},{"error",error}});
            ++cases;
        }
    };
    verify(base,true,true);
    for(const bool duplicate:{false,true}) {
        auto candidate=base;
        candidate.components.back().occurrence_id=duplicate?candidate.components.front().occurrence_id:std::string{};
        verify(candidate,false,false,"Assembly occurrence IDs must be non-empty and unique");
    }
    for(const bool original:{false,true})for(const bool aligned:{false,true}) {
        auto invalid=body;
        if(original) {
            if(aligned)invalid.mesh.original_references.triangles.back()=3;
            else invalid.mesh.original_references.triangle_references.clear();
        } else {
            if(aligned)invalid.mesh.triangles.back()=3;
            else invalid.mesh.triangle_references.clear();
        }
        auto candidate=base;candidate.components.front().calculated_source=invalid;
        verify(candidate,false,false,original?(aligned?"Component reference triangle index is invalid":
            "Assembly reference triangle data are not aligned"):(aligned?"Component viewer triangle index is invalid":
            "Assembly triangle references are not aligned"));
        candidate.components.front().visible=false;verify(candidate,true,true);
        candidate.components.front().visible=true;candidate.components.front().suppressed=true;verify(candidate,true,true);
    }
    {
        auto candidate=base;
        auto first=body,second=body;first.mesh.triangle_references.clear();
        second.mesh.triangle_references.push_back(second.mesh.triangle_references.front());
        candidate.components.front().calculated_source=first;candidate.components.back().calculated_source=second;
        // Existing alignment validation is aggregate, not per component. Do not
        // silently strengthen its acceptance contract during a speed change.
        verify(candidate,true,true);
    }
    {
        auto candidate=base;
        candidate.dependencies.push_back(assembly::AssemblyDocument::create_dependency(
            candidate.components.front().occurrence_id,"missing",assembly::ComponentDependencyKind::PlacementReference));
        verify(candidate,false,false,"Assembly component dependency is invalid");
    }
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(0,0,1,1));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);
    feature.combine_mode=document::CombineMode::Subtract;sketch.owner_container_id=feature.id;
    base.sketches.push_back(sketch);base.cuts.push_back({feature,{base.components.front().occurrence_id}});base.synchronize_history();
    verify(base,true,true);
    for(int invalid=0;invalid<4;++invalid) {
        auto candidate=base;
        if(invalid==0)candidate.sketches.clear();
        if(invalid==1)candidate.cuts.front().definition.combine_mode=document::CombineMode::Add;
        if(invalid==2)candidate.cuts.front().target_occurrence_ids.push_back(candidate.cuts.front().target_occurrence_ids.front());
        if(invalid==3)candidate.cuts.front().target_occurrence_ids.front()="missing";
        verify(candidate,false,false,invalid<2?"Assembly cut definition is invalid":
            "Assembly cut target must be a unique immediate component occurrence");
    }
    for(const auto extent:{document::ExtrusionExtent::UpToPlane,document::ExtrusionExtent::UpToSurface}) {
        auto candidate=base;auto& extrusion=candidate.cuts.front().definition.extrusion;
        extrusion.extent=extent;extrusion.target_face={"source","face",assembly::InstancePath{{base.components.front().occurrence_id}}.encoded()};
        verify(candidate,true,true);
        extrusion.target_face.semantic_key="missing";
        verify(candidate,false,false,"Assembly cut target face reference is missing");
        auto plane=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Plane);
        candidate.constructions.push_back(plane);extrusion.target_face={plane.id,"plane",{}};
        verify(candidate,true,true);
    }
    if(const auto* compare=std::getenv("ZIMA_ASSEMBLY_VALIDATION_COMPARE")) {
        std::ifstream input(compare);require(input.good(),"Assembly validation baseline is unavailable");
        require(nlohmann::json::parse(input)==outcomes,"Assembly validation outcomes differ from the frozen baseline");
    }
    if(const auto* capture=std::getenv("ZIMA_ASSEMBLY_VALIDATION_CAPTURE")) {
        require(!std::filesystem::exists(capture),"Assembly validation baseline already exists");
        std::ofstream output(capture);output<<outcomes.dump(2)<<'\n';output.close();
        require(output.good(),"Assembly validation baseline could not be saved");
    }
    std::cout<<"Assembly scene/serialization preflight: "<<cases<<" validation cases passed\n";
}
