// An editable project copy takes TURN from its owner. The catalogue stays immutable.
void heating_route(const std::filesystem::path& directory){
    using namespace workspace::frame;
    using namespace kernel;
    const auto src=std::filesystem::path("config/lib/02-ENGINEERING-TABLES/12-PIPES-VALVES")/
        "01-HEATING/02-ELBOWS/ELB-EN10253-1-3D-generated.prtz";
    const auto path=directory/"Elbow.prtz",top=directory/"Route.asmz";
    const auto stamp=source_stamp(src);
    using Part=document::PartDocument;
    auto part=Part::from_serialized(Part::load(src).serialized({},{make_stable_id(),src,path}));
    const auto table=document::parse_family_table(part.family_table);
    const auto row=std::ranges::find(table.instances,"60.3x2.9",&document::FamilyInstance::name);
    check(row!=table.instances.end(),"DN50 elbow missing");
    workspace::apply_family_variant(part,table,*row);
    part.name="Elbow";part.family_table=document::serialize_family_table({});
    const auto id=part.document_id;
    workspace::Workspace live;
    OcctKernel engine;
    live.add_part(std::move(part),{},path);
    workspace::PartCalculationPolicy policy;
    policy.reject_errors=true;policy.refresh_physical_properties=true;
    (void)workspace::regenerate_part(live,engine,id,policy);
    auto a=assembly::AssemblyDocument::create_default();
    const auto owner=a.document_id;
    a.user_parameters["ANGLE"]=a.user_parameter_values["ANGLE"][""]="90";
    a.user_parameter_order.push_back("ANGLE");
    live.add_assembly(std::move(a),top);
    const auto occurrence=live.insert_open_part(owner,id,"Elbow");
    (void)workspace::set_model_relations(live,owner,"drive(\""+occurrence+"\", TURN, angle, ANGLE)\n");
    live.activate(owner);live.display_top_level(owner);
    const auto verify=[&](const workspace::Workspace& w,double degrees){
        const auto angle=degrees*std::numbers::pi/180.;
        const auto& doc=w.open_assembly(owner)->session.document();
        const auto volume=std::numbers::pi*(60.3-2.9)*2.9*76.*angle;
        near(doc.components.at(0).calculated_source->volume/volume,1.);
        const auto reach=500.+76.*std::tan(angle/2.);
        const Point node{0,76,reach-500.};
        const Line lines[]={
            {{"","","s","a"},node,{0,76,-500}},
            {{"","","s","b"},node,{0,76.-reach*std::sin(angle),node.z+reach*std::cos(angle)}}};
        auto layout=prepare(lines);
        Draft draft({});
        draft.original.route.emplace().included.push_back(occurrence);
        draft.defaults={{"PT-EN10216-1 60.3x2.9",60.3,60.3}};draft.selected={"s"};
        draft.restore(layout);draft.remember(layout);
        const auto members=solve(layout,draft.defaults,draft.edits);
        int errors=0;
        auto input=draft.definition(layout,members,errors);
        check(!errors,"Layout failed");
        const auto seats=fixed_fittings(w,doc,input);
        const auto plan=divide_route(input,members,nullptr,[](const Section&){return StockLimits{100.,6000.};},seats);
        check(plan.pieces.size()==2,"Wrong pipe count");
        for(const auto& piece:plan.pieces)near(piece.span_mm(),500.);
    };
    verify(live,90);
    double previous=90.;
    for(int angle:{45,60,120,90,60}){
        auto& root=live.open_assembly(owner)->session;
        auto draft=root.document();
        draft.user_parameters["ANGLE"]=draft.user_parameter_values["ANGLE"][""]=std::to_string(angle);
        root.commit(std::move(draft));
        workspace::regenerate_assembly(live,engine,owner);verify(live,angle);
        check(workspace::step_document_history(live,owner,workspace::HistoryDirection::Undo),"Undo TURN");
        verify(live,previous);
        check(workspace::step_document_history(live,id,workspace::HistoryDirection::Redo),"Redo TURN");
        verify(live,angle);previous=angle;
    }
    const auto& session=live.open_part(id)->session;
    session.document().save(path,session.calculated_boundaries());
    live.open_assembly(owner)->session.document().save(top);
    workspace::Workspace reopened;
    reopened.add_assembly(assembly::AssemblyDocument::load(top),top);
    workspace::regenerate_assembly(reopened,engine,owner);
    verify(reopened,previous);
    check(stamp==source_stamp(src),"Catalogue modified");
    std::cout<<"DN50 elbow relations, port trims, history and reopen passed\n";
}

// A direct set uses two instances of the same read-only catalogue member.
// Only the two external interfaces delimit the opening in the route.
void flange_joint(const std::filesystem::path& directory){
    using namespace workspace;
    using namespace workspace::frame;
    using namespace kernel::sheet_material;
    const auto src=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES/12-PIPES-VALVES/"
        "01-HEATING/03-FLANGES/FL-EN1092-1-01-B1-PN16-04H-generated.prtz");
    const auto stamp=source_stamp(src);
    const auto stock=document::PartDocument::load(src);
    const auto table=document::parse_family_table(stock.family_table);
    const auto row=std::ranges::find(table.instances,"DN050",&document::FamilyInstance::name);
    check(row!=table.instances.end(),"DN50 flange missing");
    const auto id=stock.document_id+":family:"+row->id;
    std::vector<kernel::BodyResult> bodies;
    auto model=read_family_part(nullptr,src,id,bodies);
    const auto ports=document::RelationProgram(model.relations).routing_ports();
    check(ports.size()==2&&!bodies.empty(),"DN50 port definitions");
    const auto& geo=bodies.back().mesh.original_references;
    const auto back=resolve_routing_port(ports[0],geo),face=resolve_routing_port(ports[1],geo);
    check(back&&face&&back->clocking&&face->clocking,"DN50 mounting datums");
    const std::array layers{component_set::Layer{*face,*back}};
    const auto path=directory/"Flanges.asmz";
    for(const kernel::Vec3 z:{kernel::Vec3{1,0,0},{0,0,-1},unit({1,2,-3})}){
        const auto x=unit(cross(z,{0,1,0}));
        const PortFrame station{{120,28,5},z,x};
        const auto current=component_set::joint(station,2.,layers,layers,{14.,13.});
        check(current.has_value(),"Flange stack failed");
        check(!component_set::joint(station,2.,layers,layers,{21.,0.}),"Excess engagement accepted");
        auto doc=assembly::AssemblyDocument::create_default();
        assembly::FrameDefinition input;input.route.emplace();
        for(int i:{0,1}){
            auto item=assembly::AssemblyDocument::create_part_occurrence(i?"Second":"First",id,src,bodies.back());
            item.placement=(i?current->second:current->first).placements.front();
            assembly::capture_part_mass(item,model);
            input.route->included.push_back(item.occurrence_id);
            doc.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,item.occurrence_id);
            doc.components.push_back(std::move(item));
        }
        doc.save(path);
        Workspace live;
        live.part_write_error=[&](const auto& file){
            return std::filesystem::equivalent(file,src)?"Read only":"";
        };
        auto saved=assembly::AssemblyDocument::load(path,native_source_resolver(live));
        const auto resolved=fixed_fittings(live,saved,input);
        for(int i:{0,1}){
            const auto& seats=resolved.at(input.route->included[i]);
            const auto outward=mul(z,i?1.:-1.);
            for(int j:{0,1}){
                const auto& seat=seats[j];
                const auto v=sub(seat.point,station.point);
                near(dot(v,outward),j?1.:21.);
                near(dot(v,v),j?1.:441.);
                near(dot(seat.outward,outward),j?-1.:1.);
                check(seat.clocking.has_value(),"Flange clocking lost");
                near(dot(*seat.clocking,x),1.);
            }
        }
        const Line run{{"","","s","pipe"},sub(station.point,mul(z,500.)),add(station.point,mul(z,500.))};
        const auto members=solve(prepare(std::array{run}),{{"PT-EN10216-1 60.3x2.9",60.3,60.3}});
        const auto& ends=current->pipe_ends;
        const auto cuts=match_seats(members,{{"joint",{ends[0],ends[1]}}});
        check(cuts.at(0).size()==2,"Set must publish only two pipe stops");
        near(cuts[0][0].station,-7.);near(cuts[0][1].station,8.);
    }
    check(stamp==source_stamp(src),"Changed flange catalogue");
    std::cout<<"DN50 opposed flanges, grip, port clocking, pipe engagement and reopen passed\n";
}
