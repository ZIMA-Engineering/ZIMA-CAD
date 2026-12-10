void rotary_boundary_contract() {
    kernel::OcctKernel engine;
    for(bool internal:{false,true})for(bool stepped:{false,true}) {
        if(internal&&stepped)continue;
        std::vector<kernel::BodyResult> cache;
        auto part=document::PartDocument::load(std::string("build/shaft-tool-20261129/spline/compound-")+(internal?"hub":"shaft")+"-rotary.prtz",&cache);
        auto parent=*std::ranges::find(part.history,document::FeatureKind::MechSpline,&document::HistoryContainer::feature_kind);
        const auto section=*std::ranges::find(part.sketches,parent.feature.sketch_id,&sketcher::Sketch::id);
        const auto body=part.body_owner_for_object(parent.id)->scope.id;
        parent.mech_spline.tool_offset=3.;
        if(stepped) {
            auto outline=sketcher::Sketch::create_default();outline.plane_auto=false;
            static_cast<void>(outline.add_circle(0,0,18.));
            auto shoulder=document::PartDocument::create_feature_container(outline.id);
            outline.owner_container_id=shoulder.id;shoulder.feature.sides[0].length=20.;
            shoulder.placement.z=section.resolved_origin.z-(section.normal().z>0?20.:0.);
            part.sketches.push_back(outline);
            part.history.insert(std::ranges::find(part.history,parent.id,&document::HistoryContainer::id),shoulder);
            auto graph=part.body_history;auto owner=*graph.find(body);
            owner.entries.insert(std::ranges::find(owner.entries,parent.id,&document::PartHistoryEntry::id),
                {document::PartHistoryKind::Feature,shoulder.id});++owner.cursor;
            graph.update_body(owner);part.set_body_history(graph);
            cache=workspace::calculate_part_with_resolved_references(engine,part);
            for(const auto& [owner,error]:cache.back().calculation_errors)
                std::cerr<<"Stepped fixture "<<owner<<": "<<error<<std::endl;
            check(cache.back().calculation_errors.empty(),"Stepped spline fixture failed");
            const auto& support=parent.placement.references.front();
            std::set<std::pair<double,double>> extents;
            for(const auto& face:cache.back().body_boundaries.at(body).at(1).mesh.original_references.triangle_references)
                if(face.owner_id==support.owner_id&&face.semantic_key==support.semantic_key) {
                    check(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder,
                        "Split cylinder lost its exact support");
                    const auto& s=*face.surface;near(s.radius,15.,1.e-7);
                    const auto a=s.origin.z+s.axis.z*s.axial_min;
                    const auto b=s.origin.z+s.axis.z*s.axial_max;
                    extents.emplace(std::min(a,b),std::max(a,b));
                }
            check(extents.size()==2,"Split cylinder did not retain its two current fragments");
            near(extents.begin()->first,0.,1.e-7);near(extents.begin()->second,60.,1.e-7);
            near(extents.rbegin()->first,80.,1.e-7);near(extents.rbegin()->second,120.,1.e-7);
        }
        workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
        auto& state=*live.open_part(id);
        std::array<double,2> volumes{};
        std::array<TopoDS_Shape,2> shapes;
        for(bool trim:{false,true}) {
            parent=*state.session.document().find_container(parent.id);
            parent.mech_spline.tool_offset=3.;parent.mech_spline.trim_runout=trim;
            check(workspace::commit_mech_spline(live,engine,id,parent),"Runout toggle did not commit");
            const auto& saved=*state.session.document().find_container(parent.id);
            check(saved.mech_spline.support_diameter&&*saved.mech_spline.support_diameter==(internal?26.:30.),"Runout lost the selected cylinder diameter");
            auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();
            engine.ensure_body_properties(result);volumes[trim]=result.volume;
            const auto shape=kernel::read_calculated_body_shape(result);
            shapes[trim]=shape;
            check(BRepCheck_Analyzer(shape).IsValid(),"Runout bound created an invalid Body");
            if(stepped) {
                auto point=section.world_point(0,17.);const auto n=section.normal();
                BRepClass3d_SolidClassifier probe(shape,gp_Pnt(point.x-4*n.x,point.y-4*n.y,point.z-4*n.z),1.e-7);
                check(probe.State()==(trim?TopAbs_IN:TopAbs_OUT),"Runout trim did not preserve the larger shoulder");
            }
            const auto path=std::filesystem::path("build/bend-delete-20261129")/
                (std::string(internal?"hub-":"shaft-")+(stepped?"stepped":"uniform")+(trim?"-bounded.prtz":"-unbounded.prtz"));
            state.session.document().save(path,state.session.calculated_boundaries());
            auto reopened=document::PartDocument::load(path);
            check(reopened.find_container(parent.id)->mech_spline.trim_runout==trim,"Runout option did not persist");
            kernel::OcctKernel fresh_engine;
            auto fresh=workspace::calculate_part_with_resolved_references(fresh_engine,reopened);
            check(fresh.back().calculation_errors.empty()&&reopened.reference_errors.empty(),"Runout cold regeneration failed");
            auto cold=fresh.back().body_boundaries.at(body).back();fresh_engine.ensure_body_properties(cold);
            std::cout<<"Runout internal="<<internal<<" stepped="<<stepped<<" trim="<<trim
                <<" volume="<<std::setprecision(17)<<result.volume<<" cold="<<cold.volume<<std::endl;
            near(cold.volume,result.volume,1.e-6);
            const auto identities=[](const kernel::ViewerReferenceGeometry& refs) {
                std::set<std::string> keys;
                const auto add=[&](const char* kind,const auto& ref) {
                    keys.insert(std::string(kind)+"|"+ref.owner_id+"|"+
                        ref.semantic_key+"|"+ref.instance_path);
                };
                for(const auto& face:refs.triangle_references)add("face",face);
                for(const auto& edge:refs.edges)add("edge",edge.reference);
                for(const auto& point:refs.points)add("point",point.reference);
                for(const auto& axis:refs.axes)add("axis",axis.reference);
                return keys;
            };
            const auto cold_ids=identities(cold.mesh.original_references);
            const auto live_ids=identities(result.mesh.original_references);
            if(cold_ids!=live_ids) {
                for(const auto& key:live_ids)if(!cold_ids.contains(key))
                    std::cerr<<"Runout live-only reference: "<<key<<'\n';
                for(const auto& key:cold_ids)if(!live_ids.contains(key))
                    std::cerr<<"Runout cold-only reference: "<<key<<'\n';
            }
            check(cold_ids==live_ids,"Runout regeneration renamed topology");
            if(stepped&&!trim) {
                auto complete=document::PartDocument::load(path);
                kernel::OcctKernel full_engine;
                workspace::PartCalculationPolicy policy;policy.publish_complete_history=true;
                auto full=workspace::calculate_part_with_resolved_references(full_engine,complete,nullptr,policy);
                check(full.back().calculation_errors.empty()&&complete.reference_errors.empty(),
                    "Full publication lost the split cylinder reference");
                auto final=full.back().body_boundaries.at(body).back();full_engine.ensure_body_properties(final);
                near(final.volume,result.volume,1.e-6);
            }
            check(state.session.undo()&&state.session.redo(),"Runout Undo/Redo failed");
            check(state.session.document().find_container(parent.id)->mech_spline.trim_runout==trim,"Runout Redo lost option");
        }
        if(stepped)check(volumes[1]>volumes[0]+1.,"Trimming did not change material on the larger shoulder");
        else {
            double area{};
            for(unsigned side=0;side<2;++side) {
                BRepAlgoAPI_Cut difference(shapes[side],shapes[1-side]);
                check(difference.IsDone()&&!TopExp_Explorer(difference.Shape(),TopAbs_SOLID).More(),
                    "Runout bound changed material inside the support cylinder");
                GProp_GProps surface;BRepGProp::SurfaceProperties(shapes[side],surface,1.e-12);
                area=std::max(area,surface.Mass());
            }
            // A Boolean's 1e-7 mm boundary tolerance is a length, not a fixed
            // volume tolerance. Check both exact material differences above and
            // the volume error bound from the measured boundary area.
            near(volumes[0],volumes[1],area*Precision::Confusion());
        }
        const auto calls=kernel::body_calculation_count.load();
        for(bool visible:{true,false,true}) {
            parent=*state.session.document().find_container(parent.id);parent.feature.rotation_axis_visible=visible;
            check(workspace::commit_mech_spline(live,engine,id,parent),"Axis display toggle did not commit");
            check(kernel::body_calculation_count.load()==calls,"Axis visibility calculated material");
            check(state.session.undo()&&state.session.redo(),"Axis visibility Undo/Redo failed");
        }
        std::cout<<"Runout boundary internal="<<internal<<" stepped="<<stepped<<" volumes="<<volumes[0]<<","<<volumes[1]<<std::endl;
    }
}
