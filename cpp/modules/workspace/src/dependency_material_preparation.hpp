// Included by model_calculation.cpp after its reference-demand helpers.
// Private scheduling of resolved operands; no new authoring/persistence contract.

static bool independent_material_operand(const kernel::HistoryOperation& operation) {
    if(operation.suppressed||!operation.input_error.empty()||operation.replaces_body||
            operation.solid_state_placements||!operation.solid_state_face_transfers.empty()||
            operation.sheet_material||!operation.sheet_regions.empty()||
            (operation.operation!=kernel::BooleanOperation::Add&&
             operation.operation!=kernel::BooleanOperation::Subtract))return false;
    if(operation.feature_copy) {
        const auto& copy=*operation.feature_copy;
        return (copy.combination==kernel::BodyCombination::Mirror||
                copy.combination==kernel::BodyCombination::Pattern)&&
            (copy.copy_sources.size()==1||
                (copy.copy_sources.empty()&&!copy.source_feature_id.empty()));
    }
    if(const auto* group=std::get_if<kernel::FeatureGroupRequest>(&operation.primitive))
        return !group->children.empty()&&std::ranges::all_of(group->children,[](const auto& child) {
            return std::visit([](const auto& request) {
                using Request=std::decay_t<decltype(request)>;
                if constexpr(std::is_same_v<Request,kernel::ExtrusionRequest>)
                    return !request.surface_result&&!request.sheet_cut&&
                        request.extent!=kernel::ExtrusionRequest::Extent::ThroughAll&&
                        !request.through_all_reverse;
                else if constexpr(std::is_same_v<Request,kernel::RevolutionRequest>)
                    return !request.surface_result;
                else return request.make_solid;
            },child);
        });
    if(const auto* loft=std::get_if<kernel::LoftRequest>(&operation.primitive))return loft->make_solid;
    return false;
}

static std::vector<kernel::BodyResult> prepare_dependency_material_input(
        const kernel::OcctKernel& kernel,document::PartDocument& document,
        const std::vector<kernel::BodyResult>& previous,
        const PartCalculationPolicy& policy,bool rebuild_prefix=false) {
    const auto first=*policy.edited_history_limit;
    // A terminal edit has no dependent inputs to prepare. In particular,
    // a relief over a reference surface has no preceding solid to fuse.
    // Keep cold prefix reconstruction and multi-operand batches unchanged.
    if(first==0||(!rebuild_prefix&&first+1==document.history.size()))return {};
    kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::Deferred);
    kernel::FaceMeasurementScope measurements(false);
    const auto body_id=document.body_history.bodies().front().scope.id;
    auto operations=document.kernel_operations(true,true);
    const auto scope=operations.front().body;
    if(scope.translation!=kernel::Vec3{}||scope.rotation_degrees!=kernel::Vec3{})return {};
    for(auto& operation:operations)operation.body={};
    // Unknown consumers retain the ordinary evaluator until their input contract
    // is represented here. This does not alter their supported modeling behavior.
    for(std::size_t index=first;index<operations.size();++index)
        if(!independent_material_operand(operations[index])&&
                !std::holds_alternative<kernel::FilletRequest>(operations[index].primitive)&&
                !std::holds_alternative<kernel::ChamferRequest>(operations[index].primitive))return {};

    auto prefix_policy=policy;
    prefix_policy.calculation_operation_limit=first;
    prefix_policy.require_complete_terminal=true;
    prefix_policy.refresh_physical_properties=false;
    auto prefix=calculate_part(kernel,document,rebuild_prefix?nullptr:&previous,prefix_policy);
    if(prefix.size()!=first||!prefix.back().calculation_errors.empty())return {};
    auto flat=prefix.back().body_boundaries.at(body_id).get();
    if(flat.size()!=first)return {};
    auto material=flat.back();
    auto reference_geometry=material.mesh.original_references;
    // Unchanged original supports can be absent from a narrow rollback packet.
    // Their owners precede the edit, and their complete prefix keys must match.
    const auto old_local=previous.back().body_boundaries.find(body_id);
    if(old_local==previous.back().body_boundaries.end()||old_local->second.size()<first)return {};
    for(std::size_t index=0;index<first;++index)
        if(old_local->second[index].source_fingerprint!=flat[index].source_fingerprint)return {};
    const auto graph=part_history_dependency_graph(document);
    std::set<document::HistoryReferenceView::Owner> unchanged;
    for(const auto& [alias,owner]:graph.owners)
        if(const auto position=document.history_index(owner);position&&*position<first)
            unchanged.emplace(alias,"");
    auto original_sources=previous.back().mesh.original_references;
    document::history_reference_detail::retain(original_sources,unchanged,true);
    if(!rebuild_prefix)reference_geometry=std::move(original_sources);

    const auto output=history_output_policy(document,true,document.kernel_operations(true,true));
    const auto demands=history_boundary_reference_demands(document,document.kernel_operations(true,true));
    std::vector<std::string> owners;
    for(const auto& operation:operations)owners.push_back(operation.owner_id);
    std::map<std::string,kernel::BodyResult> sources;
    std::vector<kernel::BodyResult> pending;
    std::vector<std::size_t> indices;
    std::optional<kernel::BooleanOperation> combination;
    const auto keys=[&] {
        std::vector<std::string> result;
        for(std::size_t index=1;index<=operations.size();++index)
            result.push_back(kernel::history_fingerprint(operations,index));
        return result;
    };
    const auto cover=[&](kernel::BodyResult& packet,std::size_t index) {
        if(const auto required=output.reference_output_owners.find(owners[index]);
                required!=output.reference_output_owners.end()) {
            std::vector<document::ConstructionReference> requested;
            for(const auto& [owner,key,path]:required->second)requested.push_back({path,owner,key});
            const document::PlacementReferenceGeometryIndex originals(packet.mesh.original_references,requested);
            kernel::ViewerReferenceGeometry visible;
            visible.edges=packet.mesh.edges;visible.points=packet.mesh.points;visible.axes=packet.mesh.axes;
            visible.triangles=packet.mesh.triangles;visible.triangle_references=packet.mesh.triangle_references;
            const document::PlacementReferenceGeometryIndex current(visible,requested);
            for(const auto& reference:requested)
                if(!originals.contains(reference)&&!current.contains(reference))
                    throw std::runtime_error("Prepared boundary is missing a required reference");
            packet.history_reference_coverage.insert(required->second.begin(),required->second.end());
        }
    };
    const auto flush=[&] {
        if(pending.empty())return;
        const auto start=std::chrono::steady_clock::now();
        const auto fingerprints=keys();
        double tolerance=1.e-7;
        for(const auto index:indices)tolerance=std::max(tolerance,operations[index].boolean_tolerance);
        const auto last=indices.back();
        // Independent copied cutters share one input Body. Prepare their
        // exact rollback checkpoints from prefixes of the tool list while
        // the complete Cut is calculated once. Each worker owns its kernel;
        // neither mutable live caches nor document state cross threads.
        std::vector<std::future<std::vector<std::pair<std::size_t,kernel::BodyResult>>>> checkpoints;
        if(*combination==kernel::BooleanOperation::Subtract&&pending.size()>1) {
            std::vector<std::size_t> required;
            for(std::size_t count=1;count<pending.size();++count)
                if(output.retained_output_owners.contains(owners[indices[count-1]]))required.push_back(count);
            const auto workers=std::min<std::size_t>(3,required.size());
            for(std::size_t worker=0;worker<workers;++worker)
                checkpoints.push_back(std::async(std::launch::async,[&,required,worker,workers] {
                    kernel::OcctKernel checkpoint_kernel;
                    kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::Deferred);
                    kernel::FaceMeasurementScope measurements(false);
                    std::vector<std::pair<std::size_t,kernel::BodyResult>> ready;
                    for(std::size_t next=worker;next<required.size();next+=workers) {
                        const auto count=required[next];const auto index=indices[count-1];
                        double prefix_tolerance=1.e-7;
                        for(std::size_t tool=0;tool<count;++tool)
                            prefix_tolerance=std::max(prefix_tolerance,operations[indices[tool]].boolean_tolerance);
                        ready.emplace_back(index,checkpoint_kernel.calculate_subtract_block(material,
                            std::span<const kernel::BodyResult>(pending).first(count),
                            std::span<const std::size_t>(indices).first(count),owners,prefix_tolerance,
                            operations[index].mesh_deflection,fingerprints[index],true,{},fingerprints,
                            index<old_local->second.size()?&old_local->second[index]:nullptr));
                    }
                    return ready;
                }));
        }
        auto result=*combination==kernel::BooleanOperation::Add
            ?kernel.calculate_add_block(material,pending,indices,owners,tolerance,
                operations[last].mesh_deflection,fingerprints[last],fingerprints,true,{},
                last<old_local->second.size()?&old_local->second[last]:nullptr)
            :kernel.calculate_subtract_block(material,pending,indices,owners,tolerance,
                operations[last].mesh_deflection,fingerprints[last],true,{},fingerprints,
                last<old_local->second.size()?&old_local->second[last]:nullptr);
        for(auto& checkpoint:checkpoints)for(auto& [index,packet]:checkpoint.get()) {
            cover(packet,index);flat[index]=std::move(packet);
        }
        cover(result,last);
        flat[last]=result;
        material=std::move(result);
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Part dependency batch: first=%zu count=%zu ms=%.3f\n",indices.front(),indices.size(),
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        pending.clear();indices.clear();combination.reset();
    };
    const auto prepare_definition=[&](std::size_t index) {
        if(!demands.contains(owners[index]))return;
        auto stage=std::chrono::steady_clock::now();
        const auto mark=[&](const char* phase) {
            const auto now=std::chrono::steady_clock::now();
            if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
                "Part operand definition: index=%zu phase=%s ms=%.3f\n",index,phase,
                std::chrono::duration<double,std::milli>(now-stage).count());
            stage=now;
        };
        auto prepared=document;
        prepared.history.resize(index+1);
        auto body=prepared.body_history.bodies().front();
        body.entries.resize(index+1);body.cursor=index+1;
        prepared.history_order=body.entries;prepared.history_cursor=index+1;
        prepared.body_history.update_body(std::move(body));
        std::erase_if(prepared.sketches,[&](const auto& sketch){return !prepared.find_container(sketch.owner_container_id);});
        std::vector<document::ConstructionReference> placements;
        document::visit_part_placement_references(prepared,[&](const auto& reference){placements.push_back(reference);});
        prepared.resolve_constructions(document::PlacementReferenceGeometryIndex(reference_geometry,placements).select(placements));
        mark("placement");
        auto& current=prepared.history.back();
        std::vector<document::ConstructionReference> requested;
        const auto sketch_references=[&](const auto& sketch) {
            for(const auto& reference:sketch.external_references)
                requested.push_back({reference.source_instance_path,reference.source_owner_id,reference.source_semantic_key});
        };
        for(const auto& sketch:prepared.sketches)if(sketch.owner_container_id==current.id)sketch_references(sketch);
        document::visit_feature_sketches(current,[&](const auto& data,std::size_t){sketch_references(sketcher::Sketch::from_serialized(data));});
        if(current.feature_kind==document::FeatureKind::Feature)for(const auto& side:current.feature.sides)
            for(const auto& target:side.targets)requested.push_back({target.reference.instance_path,target.reference.owner_id,target.reference.semantic_key});
        // Generated faces (for example thin-wall outside faces) are supplied
        // by the current bounded material packet, as in ordinary Sketch
        // refresh. They need not occur in the original-profile packet.
        auto query=material;
        // A projected curve also consumes its source endpoints/incidence.
        // Retain the requested original owners' complete packets instead of
        // selecting only the named curve and dropping that exact support data.
        std::set<document::HistoryReferenceView::Owner> reference_owners;
        for(const auto& reference:requested)reference_owners.emplace(reference.owner_id,reference.instance_path);
        query.mesh.original_references=reference_geometry;
        document::history_reference_detail::retain(query.mesh.original_references,reference_owners,true);
        // A Body-edge/face-intersection consumer closes the preceding material
        // run. Its query therefore owns the actual bounded solid, never a
        // compound of uncombined operands disguised as the current Body.
        std::vector<kernel::BodyResult> local(index);
        if(index)local.back()=query;
        query.body_boundaries.clear();query.body_boundaries[body_id]=std::move(local);
        const std::vector<kernel::BodyResult> query_state{std::move(query)};
        mark("reference-input");
        static_cast<void>(refresh_owned_sketch_external_references(prepared,query_state,kernel,current.id));
        mark("sketch-references");
        if(current.feature_kind==document::FeatureKind::Feature)for(auto& side:current.feature.sides)
            for(auto& target:side.targets)target=prepare_profile_end_target(prepared,query_state,current,target);
        mark("profile-targets");
        if(const auto error=prepared.reference_errors.find(current.id);error!=prepared.reference_errors.end())
            throw std::runtime_error(error->second);
        document.history[index]=current;
        for(auto& sketch:prepared.sketches)if(sketch.owner_container_id==current.id) {
            const auto target=std::ranges::find(document.sketches,sketch.id,&sketcher::Sketch::id);
            if(target==document.sketches.end())throw std::runtime_error("Prepared Sketch owner is unavailable");
            *target=std::move(sketch);
        }
        operations=document.kernel_operations(true,true);
        for(auto& operation:operations)operation.body={};
        mark("operations");
    };
    for(std::size_t index=first;index<operations.size();++index) {
        const auto start=std::chrono::steady_clock::now();
        const bool standalone=independent_material_operand(operations[index]);
        // A copy of an already prepared cutter consumes its authored operand
        // and placement, not the preceding cut's resulting Body. Its full
        // rollback checkpoint is still published by flush().
        const bool independent_cut_copy=standalone&&operations[index].feature_copy&&
            operations[index].operation==kernel::BooleanOperation::Subtract&&
            combination==kernel::BooleanOperation::Subtract&&!demands.contains(owners[index]);
        if(!standalone||output.input_boundary_consumers.contains(owners[index])||
                (index&&output.retained_output_owners.contains(owners[index-1])&&!independent_cut_copy)||
                (combination&&*combination!=operations[index].operation))flush();
        prepare_definition(index);
        const auto& operation=operations[index];
        if(!standalone) {
            auto through=operations;through.resize(index+1);
            flat=kernel.evaluate_history_incremental(through,flat);
            if(flat.size()!=index+1||!flat.back().calculation_errors.empty())
                throw std::runtime_error("Dependent material treatment failed");
            cover(flat.back(),index);
            material=flat.back();
            // The complete material packet already contains the preceding
            // original layers. Appending it would duplicate their triangles
            // and turn an ordinary closed projected contour into an invalid
            // multiple-incidence contour.
            reference_geometry=material.mesh.original_references;
            continue;
        }
        kernel::BodyResult tool;
        if(operation.feature_copy) {
            const auto& copy=*operation.feature_copy;
            const auto source_id=copy.copy_sources.empty()?copy.source_feature_id:copy.copy_sources.front().feature_id;
            const auto found=sources.find(source_id);
            if(found==sources.end())throw std::runtime_error("Prepared copy operand is unavailable");
            tool=copy.combination==kernel::BodyCombination::Mirror
                ?kernel.mirror_body(found->second,copy.mirror_plane,operation.owner_id)
                :kernel.pattern_body(found->second,copy.pattern,operation.owner_id);
        } else if(std::holds_alternative<kernel::FeatureGroupRequest>(operation.primitive)) {
            std::vector<kernel::OrderedUpToPatch> patches;
            std::map<const kernel::BodyResult*,kernel::BodySnapshot> native_bodies;
            const auto append=[&](const kernel::ExtrusionLimit& target) {
                if(!target.reference.valid())return;
                kernel::OrderedUpToPatch patch;patch.target=target;patch.source_reference=target.reference;
                const auto found=sources.find(target.reference.owner_id);
                auto native=std::make_shared<kernel::OrderedUpToSource>();
                const auto* source=found==sources.end()?&material:&found->second;
                const auto [snapshot,inserted]=native_bodies.try_emplace(source,*source);
                static_cast<void>(inserted);
                native->body=snapshot->second;
                native->reference=target.reference;patch.native_source=std::move(native);
                patches.push_back(std::move(patch));
            };
            for(const auto& child:std::get<kernel::FeatureGroupRequest>(operation.primitive).children)
                std::visit([&](const auto& request) {
                    if constexpr(requires {request.target_face;}) {
                        if(request.target_face.valid()) {
                            kernel::ExtrusionLimit target;target.reference=request.target_face;
                            target.datum=request.target_is_datum;target.origin=request.target_plane_origin;
                            target.normal=request.target_plane_normal;append(target);
                        }
                        if(request.reverse_limit)append(*request.reverse_limit);
                    }
                    if constexpr(requires {request.end_limit;})if(request.end_limit)append(*request.end_limit);
                    if constexpr(requires {request.ordered_end_limit;})if(request.ordered_end_limit)
                        for(const auto& patch:request.ordered_end_limit->patches)append(patch.target);
                },child);
            tool=kernel.calculate_feature_tool(operation,material,{},material,patches);
        } else {
            tool=kernel.calculate_feature_tool(operation,{}, {}, {}, {});
            if(!tool.calculation_errors.empty())
                throw std::runtime_error("Prepared independent operand failed");
        }
        append_reference_geometry(reference_geometry,tool.mesh.original_references);
        sources.emplace(operation.owner_id,tool);
        pending.push_back(std::move(tool));indices.push_back(index);combination=operation.operation;
        kernel::BodyResult deferred;
        deferred.physical_properties_current=false;
        deferred.source_fingerprint=kernel::history_fingerprint(operations,index+1);
        deferred.mesh.original_references=reference_geometry;
        cover(deferred,index);flat.push_back(std::move(deferred));
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Part prepared operand: index=%zu ms=%.3f\n",index,
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    }
    flush();
    kernel::BodyResult retained;
    retained.body_boundaries[body_id]=std::move(flat);
    const std::vector<kernel::BodyResult> wrapped{std::move(retained)};
    // The ordinary Body evaluator owns document publication, placement and
    // provenance. Exact local fingerprints reuse the prepared material history.
    return calculate_part(kernel,document,&wrapped,policy);
}
