void native_point_limits(const kernel::OcctKernel& kernel) {
    unsigned boolean_cases=0;
    for(unsigned mode=0;mode<3;++mode)for(bool reverse:{false,true}) {
        const double sign=reverse?-1.:1.;
        auto inputs=profile();
        auto feature=*std::ranges::find_if(inputs,[](const auto& operation){return std::holds_alternative<kernel::ExtrusionRequest>(operation.primitive);});
        test::ProfilePrism stock{4,4,sign*10};stock.translation={20,0,0};
        test::ProfilePrism notch{6,2,sign*8};notch.translation={19,-1,sign*6};
        kernel::HistoryOperation stop{"boolean-point-stock",stock,kernel::BooleanOperation::Add};stop.body=feature.body;
        if(mode==1)stop.body.id+="-point-source";
        kernel::HistoryOperation cut{"boolean-point-cut",notch,kernel::BooleanOperation::Subtract};cut.body=stop.body;
        auto previous=kernel.evaluate_history({stop,cut});
        const auto& points=previous.back().mesh.points;
        const auto selected=std::ranges::find_if(points,[&](const auto& point) {
            return point.reference.owner_id==cut.owner_id&&point.reference.semantic_key.starts_with("boolean:")&&
                std::abs(point.position.z-sign*6)<1e-8;
        });
        check(selected!=points.end(),"Boolean intersection has no native result vertex");
        const auto identity=selected->reference;
        if(mode==2) {
            test::ProfilePrism tool{1,1,sign*12};tool.translation={20.5,2,0};feature.primitive=static_cast<kernel::ExtrusionRequest>(tool);
            feature.operation=kernel::BooleanOperation::Subtract;
        }
        auto& request=std::get<kernel::ExtrusionRequest>(feature.primitive);
        request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;request.target_is_point=true;
        request.direction={0,0,sign*12};request.target_is_datum=false;
        request.target_face={identity.owner_id,identity.semantic_key,identity.instance_path};
        request.target_plane_origin={999,999,999};request.target_plane_normal=request.direction;
        std::vector<kernel::HistoryOperation> operations{stop,cut,feature};
        for(double length:{6.,7.,5.,6.}) {
            notch.translation.z=sign*length;operations[1].primitive=static_cast<kernel::ExtrusionRequest>(notch);
            previous=kernel.evaluate_history_incremental(operations,previous);
            check(previous.back().calculation_errors.empty(),"Boolean result vertex cannot drive a native point limit");
            // A reference to a new Boolean point must not retain an additional
            // complete solid. Inspect the persisted reference layer itself,
            // independently of the ordinary incremental body cache.
            bool point_layer=false;
            const auto inspect_layers=[&](const auto& self,const kernel::BodyResult& result)->void {
                if(result.incremental_history)for(const auto& frame:result.incremental_history->frames)
                    for(const auto& layer:frame.original_layers)
                        if(std::ranges::any_of(layer->kernel_vertices,[&](const auto& binding) {
                            return binding.reference.owner_id==identity.owner_id&&
                                binding.reference.semantic_key==identity.semantic_key;
                        })) {
                            check(layer->kernel_faces.empty()&&layer->kernel_edges.empty()&&!layer->solid_present&&
                                layer->body_outputs.empty()&&layer->mesh.triangles.empty(),
                                "Boolean point reference retained an extra body instead of isolated vertices");
                            point_layer=true;
                        }
                for(const auto& [id,body]:result.body_outputs)self(self,body.get());
                for(const auto& [id,boundaries]:result.body_boundaries)
                    for(const auto& boundary:boundaries)self(self,boundary);
            };
            inspect_layers(inspect_layers,previous.back());
            check(point_layer,"Boolean point has no persisted vertex-only reference layer");
            const double expected=120+4*length+(mode==2?-length:25*std::numbers::pi*length);
            near(previous.back().volume,expected);
            const auto reused=kernel.evaluate_history_incremental(operations,previous);near(reused.back().volume,expected);
            kernel::OcctKernel cold;const auto rebuilt=cold.evaluate_history_incremental(operations,previous);
            check(rebuilt.back().calculation_errors.empty(),"Boolean point target failed cold persisted ancestry reuse");near(rebuilt.back().volume,expected);
            kernel::OcctKernel fresh;near(fresh.evaluate_history(operations).back().volume,expected);
            check(request.target_face.owner_id==identity.owner_id&&request.target_face.semantic_key==identity.semantic_key,
                "Boolean result target changed identity after a source edit");
        }
        auto broken=operations;
        std::get<kernel::ExtrusionRequest>(broken.back().primitive).target_face.semantic_key="missing-boolean-vertex";
        bool rejected=false;try {const auto failed=kernel.evaluate_history_incremental(broken,previous);rejected=!failed.back().calculation_errors.empty();}
        catch(const std::exception&){rejected=true;}
        check(rejected,"Missing Boolean vertex used stale display coordinates");++boolean_cases;
    }
    std::cout<<"Native-point Boolean intersections: "<<boolean_cases<<" same/cross-Body, add/subtract and forward/reverse cases; repeated source edits, warm/cold ancestry and missing-reference rejection passed\n";
    unsigned cases=0;
    for(bool separate_body:{false,true})for(bool reverse:{false,true})for(bool symmetric:{false,true}) {
        auto operations=profile();
        const auto target_index=static_cast<std::size_t>(std::ranges::find_if(operations,[](const auto& operation) {
            return std::holds_alternative<kernel::ExtrusionRequest>(operation.primitive);
        })-operations.begin());
        check(target_index<operations.size(),"Missing native-point target fixture");
        test::ProfilePrism stock;stock.length=2;stock.width=2;stock.height=reverse?-7:7;stock.translation={20,0,0};
        kernel::HistoryOperation stop{"native-stop",stock,kernel::BooleanOperation::Add};
        stop.body=operations[target_index].body;
        if(separate_body)stop.body.id+="-point-source";
        operations.insert(operations.begin()+static_cast<std::ptrdiff_t>(target_index),stop);
        const std::vector<kernel::HistoryOperation> prefix(operations.begin(),operations.begin()+static_cast<std::ptrdiff_t>(target_index+1));
        auto previous=kernel.evaluate_history(prefix);
        const auto& points=previous.back().mesh.original_references.points;
        const auto selected=std::ranges::find_if(points,[&](const auto& point) {
            return point.reference.owner_id=="native-stop"&&std::abs(point.position.z-(reverse?-7.:7.))<1e-8;
        });
        check(selected!=points.end(),"Native source vertex was not published");
        const auto identity=selected->reference;
        auto& request=std::get<kernel::ExtrusionRequest>(operations[target_index+1].primitive);
        request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
        request.direction={0,0,reverse?-12.:12.};request.symmetric_limit=symmetric;
        request.target_face={identity.owner_id,identity.semantic_key,identity.instance_path};
        request.target_is_point=true;request.target_is_datum=false;
        // This intentionally wrong display snapshot must never define the cap.
        request.target_plane_origin={999,999,999};request.target_plane_normal=request.direction;
        for(double length:{7.,9.,6.,8.}) {
            std::get<kernel::ExtrusionRequest>(operations[target_index].primitive).direction.z=reverse?-length:length;
            previous=kernel.evaluate_history_incremental(operations,previous);
            check(previous.back().calculation_errors.empty(),"Native-point limit failed after changing its source");
            near(previous.back().volume,4*length+25*std::numbers::pi*length*(symmetric?2:1));
            const auto reused=kernel.evaluate_history_incremental(operations,previous);
            near(reused.back().volume,previous.back().volume);
            check(reused.back().source_fingerprint==previous.back().source_fingerprint,"Unchanged native-point limit changed identity");
            kernel::OcctKernel cold;
            const auto rebuilt=cold.evaluate_history_incremental(operations,previous);
            near(rebuilt.back().volume,previous.back().volume);
            kernel::OcctKernel uncached;
            const auto fresh=uncached.evaluate_history(operations);
            check(fresh.back().calculation_errors.empty(),"Uncached native-point regeneration failed");
            near(fresh.back().volume,previous.back().volume);
            check(request.target_face.owner_id==identity.owner_id&&request.target_face.semantic_key==identity.semantic_key,
                "Native-point limit lost its source identity");
        }
        auto broken=operations;
        std::get<kernel::ExtrusionRequest>(broken[target_index+1].primitive).target_face.semantic_key="missing-native-vertex";
        bool rejected=false;
        try {static_cast<void>(kernel.evaluate_history_incremental(broken,previous));}
        catch(const std::exception&) {rejected=true;}
        check(rejected,"Missing native vertex silently used its old coordinates");
        ++cases;
    }
    std::cout<<"Native-point limits: "<<cases<<" same/cross-Body, forward/reverse and symmetric cases; repeated source edits, incremental/cold reuse and missing-reference rejection passed\n";
    unsigned transformed_cases=0;
    for(double angle:{45.,90.})for(bool reverse:{false,true})for(double correction:{0.,1.,-1.}) {
        auto inputs=profile();
        auto feature=*std::ranges::find_if(inputs,[](const auto& operation){return std::holds_alternative<kernel::ExtrusionRequest>(operation.primitive);});
        test::ProfilePrism stock;stock.length=stock.width=2;stock.height=reverse?-7:7;stock.translation={20,0,0};
        kernel::HistoryOperation stop{"transformed-point-source",stock,kernel::BooleanOperation::Add};stop.body.id="point-source-body";
        const auto packet=kernel.evaluate_history({stop}).back().mesh.original_references;
        const auto point=std::ranges::find_if(packet.points,[&](const auto& p){return p.reference.owner_id==stop.owner_id&&std::abs(p.position.z-(reverse?-7.:7.))<1e-8;});
        check(point!=packet.points.end(),"Transformed native point fixture is missing its vertex");
        auto& request=std::get<kernel::ExtrusionRequest>(feature.primitive);
        request.direction={0,0,reverse?-12.:12.};request.target_is_point=true;
        request.target_face={point->reference.owner_id,point->reference.semantic_key,point->reference.instance_path};
        request.target_plane_origin={999,999,999};request.target_plane_normal=request.direction;
        request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
        if(correction!=0) {
            kernel::OrderedUpToPatch patch;patch.source_reference=request.target_face;
            patch.target={true,request.target_face,false,{999,999,999},request.direction,{},true};
            kernel::OrderedUpToLimit limit;limit.patches.push_back(patch);limit.path_correction=correction;
            request.ordered_end_limit=limit;request.extent=kernel::ExtrusionRequest::Extent::Blind;
        }
        stop.body.rotation_degrees={0,angle,0};feature.body.rotation_degrees=stop.body.rotation_degrees;
        stop.body.translation={10,0,2};feature.body.translation={5,0,1};feature.body.id="point-target-body";
        std::vector<kernel::HistoryOperation> operations{stop,feature};std::vector<kernel::BodyResult> previous;
        for(double x:{10.,10.5,9.,10.}) {
            try {
            operations.front().body.translation.x=x;
            previous=kernel.evaluate_history_incremental(operations,previous);
            check(previous.back().calculation_errors.empty(),"Transformed native-point target became unresolved");
            const double radians=angle*std::numbers::pi/180.;
            const double length=7+(reverse?-1.:1.)*((x-5)*std::sin(radians)+std::cos(radians))+correction;
            near(previous.back().volume,28+25*std::numbers::pi*length);
            kernel::OcctKernel cold;const auto rebuilt=cold.evaluate_history(operations);
            near(rebuilt.back().volume,previous.back().volume);
            } catch(const kernel::OrderedUpToError& error) {
                throw std::runtime_error("Native-point transformed case: angle="+std::to_string(angle)+", reverse="+std::to_string(reverse)+
                    ", correction="+std::to_string(correction)+", x="+std::to_string(x)+", failure="+std::to_string(static_cast<int>(error.failure)));
            }
        }
        if(angle==90.&&reverse&&correction==-1.) {
            operations.front().body.translation.x=11.;bool rejected=false;
            try {static_cast<void>(kernel.evaluate_history_incremental(operations,previous));}
            catch(const kernel::OrderedUpToError& error) {rejected=error.failure==kernel::OrderedUpToFailure::EmptyPatch;}
            check(rejected,"Zero length after point-target correction was not rejected");
        }
        ++transformed_cases;
    }
    std::cout<<"Native-point limits: "<<transformed_cases<<" rotated cross-Body direction/correction cases, repeated Body moves and uncached regeneration passed\n";
    {
        auto inputs=profile();
        auto feature=*std::ranges::find_if(inputs,[](const auto& operation){return std::holds_alternative<kernel::ExtrusionRequest>(operation.primitive);});
        test::ProfilePrism stock;stock.length=stock.width=2;stock.height=7;stock.translation={20,0,0};
        kernel::HistoryOperation stop{"trimmed-point-source",stock,kernel::BooleanOperation::Add};stop.body.id="trimmed-source-body";
        const auto packet=kernel.evaluate_history({stop}).back().mesh.original_references;
        const auto point=std::ranges::find_if(packet.points,[](const auto& p){return p.reference.owner_id=="trimmed-point-source"&&std::abs(p.position.z-7.)<1e-8;});
        check(point!=packet.points.end(),"Trimmed original point fixture is missing its vertex");
        test::ProfilePrism tool;tool.length=tool.width=2;tool.height=4;tool.translation={20,0,6};
        kernel::HistoryOperation cut{"trim-original-point",tool,kernel::BooleanOperation::Subtract};cut.body=stop.body;
        auto& request=std::get<kernel::ExtrusionRequest>(feature.primitive);
        request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;request.target_is_point=true;
        request.target_face={point->reference.owner_id,point->reference.semantic_key,point->reference.instance_path};
        request.target_plane_origin={999,999,999};request.target_plane_normal={0,0,1};feature.body.id="original-point-consumer";
        std::vector<kernel::HistoryOperation> operations{stop,cut,feature};std::vector<kernel::BodyResult> previous;
        for(double length:{7.,9.,8.}) {
            std::get<kernel::ExtrusionRequest>(operations.front().primitive).direction.z=length;
            previous=kernel.evaluate_history_incremental(operations,previous);
            check(previous.back().calculation_errors.empty(),"Trimming the result lost an original vertex target");
            near(previous.back().volume,24+25*std::numbers::pi*length);
            kernel::OcctKernel cold;near(cold.evaluate_history(operations).back().volume,previous.back().volume);
        }
    }
    std::cout<<"Native-point limits: original vertex retained after result trimming and repeated source edits passed\n";
    {
        test::ProfilePrism stock;stock.length=stock.width=2;stock.height=7;stock.translation={20,0,0};
        const auto solid=kernel.evaluate_history({{"export-point-source",stock,kernel::BooleanOperation::Add}}).back();
        const auto path=std::filesystem::temp_directory_path()/("native-point-"+profile_document().document_id+".step");
        kernel.export_step({{solid,{},{}}},path.string());
        const auto imported=kernel.import_step_components({{path.string(),{},{},{},"frozen-point-source"}}).front();
        kernel::StepRequest frozen;frozen.source_path=path.string();frozen.reference_owner_id="frozen-point-source";
        frozen.frozen_brep=std::make_shared<const std::string>(imported.kernel_shape);frozen.topology=imported.imported_step_topology;
        std::filesystem::remove(path);
        const auto& points=imported.mesh.original_references.points;
        const auto point=std::ranges::find_if(points,[](const auto& p){return p.reference.owner_id=="frozen-point-source"&&std::abs(p.position.z-7.)<1e-8;});
        check(point!=points.end(),"Imported STEP target vertex has no source identity");
        for(bool separate_body:{false,true}) {
            auto inputs=profile();
            auto feature=*std::ranges::find_if(inputs,[](const auto& operation){return std::holds_alternative<kernel::ExtrusionRequest>(operation.primitive);});
            kernel::HistoryOperation stop{"frozen-point-source",frozen,kernel::BooleanOperation::Add};stop.body=feature.body;
            if(separate_body)stop.body.id+="-source";
            auto& request=std::get<kernel::ExtrusionRequest>(feature.primitive);
            request.extent=kernel::ExtrusionRequest::Extent::UpToPlane;request.target_is_point=true;
            request.target_face={point->reference.owner_id,point->reference.semantic_key,point->reference.instance_path};
            request.target_plane_origin={999,999,999};request.target_plane_normal={0,0,1};
            std::vector<kernel::HistoryOperation> operations{stop,feature};std::vector<kernel::BodyResult> previous;
            for(double offset:{0.,2.,-1.}) {
                std::get<kernel::StepRequest>(operations.front().primitive).translation.z=offset;
                previous=kernel.evaluate_history_incremental(operations,previous);
                check(previous.back().calculation_errors.empty(),"Frozen imported vertex target became unresolved");
                near(previous.back().volume,28+25*std::numbers::pi*(7+offset));
                kernel::OcctKernel cold;near(cold.evaluate_history(operations).back().volume,previous.back().volume);
            }
        }
    }
    std::cout<<"Native-point limits: frozen STEP vertex identities, same/cross-Body placement edits and cold rebuild without the import file passed\n";
}
