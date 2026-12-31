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

// The selected support pair survives angle changes and reversed source lines.
// The elbow is an independent Part. Its catalogue and the old undo files stay put.
void automatic_elbow(const std::filesystem::path& directory){
    using namespace workspace::frame;
    using namespace kernel::sheet_material;
    const auto root=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES");
    const auto file=directory/"Oblique.asmz";
    assembly::AssemblyDocument::create_default().save(file);
    const std::string stock="PT-EN10216-1 60.3x2.9";
    const StockPaths paths{
        {stock,root/"15-SEMI-FINISHED/08-TUBES/02-SEAMLESS/PT-EN10216-1-generated.prtz"},
        {elbow_series,root/"12-PIPES-VALVES/01-HEATING/02-ELBOWS/ELB-EN10253-1-3D-generated.prtz"}};
    auto next=assembly::AssemblyDocument::create_default();
    workspace::Workspace live;
    kernel::OcctKernel engine;
    std::string elbow;
    auto previous=assembly::FrameDefinition{};
    previous.id=kernel::make_stable_id();previous.route.emplace();
    const Point corner{42,43,-5},axis=unit({1,1,1}),side=unit({0,1,-1});
    double last_angle=0.;
    for(double deg:{90.,48.75,110.,65.,65.}){
        const auto angle=deg*std::numbers::pi/180.;
        const auto a=mul(axis,-1.),b=add(mul(axis,std::cos(angle)),mul(side,std::sin(angle)));
        Line lines[]={{{"","","s","a"},corner,add(corner,mul(a,500.)),"p","q"},
                      {{"","","s","b"},corner,add(corner,mul(b,600.)),"r","s"}};
        if(deg>100.){
            std::swap(lines[1].a,lines[1].b);
            std::swap(lines[1].first_point,lines[1].second_point);
        }
        auto layout=prepare(lines);
        Draft draft(route_input(previous));
        draft.defaults={{stock,60.3,60.3}};draft.selected={"s"};
        draft.restore(layout);draft.remember(layout);
        auto members=solve(layout,draft.defaults,draft.edits);
        int errors=0;
        auto input=draft.definition(layout,members,errors);
        check(!errors,"Oblique elbow layout");
        if(elbow.empty()){
            elbow=kernel::make_stable_id();
            input.route->elbows.push_back({{input.positions[0].occurrence+"/p",input.positions[1].occurrence+"/r"},elbow});
        }
        Output output;
        const auto count=kernel::body_calculation_count.load();
        const SourceLines sources{{Draft::key(lines[0]),&lines[0]},{Draft::key(lines[1]),&lines[1]}};
        const auto changed=last_angle==0.?prepare_route(live,file,engine,next,input,paths,members,output):
            refresh_frame(live,file,engine,next,previous,sources,[&]()->const StockPaths&{return paths;},output);
        check(changed==(last_angle!=deg),"Unexpected reuse or recalculation of elbow");
        if(!changed){
            check(output.created.empty()&&kernel::body_calculation_count.load()==count,"Unchanged elbow regenerated");
            continue;
        }
        last_angle=deg;
        save_frame_output(next,file,output);
        previous=next.frames.at(0);
        check(next.components.size()==3&&previous.positions.size()==3&&previous.positions.back().occurrence==elbow,
              "Elbow identity or component count");
        const auto* part=next.find_occurrence(elbow);
        const auto bend=document::PartDocument::load(part->source_path);
        near(std::stod(bend.user_parameters.at("TURN")),deg);
        near(part->calculated_source->volume/(std::numbers::pi*(60.3-2.9)*2.9*76.*angle),1.);
        assembly::FrameDefinition query;
        query.route.emplace().included.push_back(elbow);
        const auto seats=fixed_fittings(live,next,query).at(elbow);
        const auto setback=76.*std::tan(angle*.5);
        for(int i:{0,1}){
            const auto leg=i?b:a;
            const auto err=sub(seats[i].point,add(corner,mul(leg,setback)));
            near(std::sqrt(dot(err,err)),0.);
            near(dot(leg,seats[i].outward),1.);
            const auto& p=previous.positions[i];
            const auto delta=sub(p.first,p.last);
            near(std::sqrt(dot(delta,delta)),(i?600.:500.)-setback);
        }
    }
    // One of two R181 elbows is removed. The short 119 mm leg now
    // terminates at a mitre on the other side. Its shortest wall is 52.5.
    const auto tube=root/"15-SEMI-FINISHED/08-TUBES/01-STRUCTURAL/CHS-EN10219-generated.prtz";
    const auto template_part=document::PartDocument::load(tube);
    const Line rail{{"","","s","leg"},{0,0,0},{300,0,0},"a","b"};
    for(int e:{0,1}){
        auto m=solve(prepare(std::array{rail}),{{"CHS-EN10219 133x4",133,133}}).front();
        m.slope[e]=1.;
        auto piece=stock_piece(m,e?31.:-150.,e?150.:-31.,!e,e);
        near(piece.blank_mm(),185.5);
        near(piece.midpoint.x-piece.reach_mm[0],e?181.:0.);
        near(piece.midpoint.x+piece.reach_mm[1],e?300.:119.);
        const auto item=make_member(engine,template_part,tube,directory/(e?"Right.prtz":"Left.prtz"),piece);
        near(item.calculated_source->volume/(std::numbers::pi*129.*4.*119.),1.);
        try{
            (void)stock_piece(m,e?90.:-150.,e?150.:-90.,!e,e);
            check(false,"Invalid tube stock survived");
        }catch(const std::runtime_error& error){
            check(std::string_view(error.what())=="No feasible stock lengths.","Unexpected stock error");
        }
    }
    std::cout<<"Automatic oblique elbow, angle edits, reverse and trims passed\n";
}

void automatic_flange_set(const std::filesystem::path& directory){
    using namespace workspace::frame;
    using namespace kernel::sheet_material;
    const auto root=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES");
    const auto heating=root/"12-PIPES-VALVES/01-HEATING";
    const auto file=directory/"Flanged.asmz";
    auto doc=assembly::AssemblyDocument::create_default();
    doc.save(file);
    const std::string stock="PT-EN10216-1 60.3x2.9";
    const StockPaths paths{
        {stock,root/"15-SEMI-FINISHED/08-TUBES/02-SEAMLESS/PT-EN10216-1-generated.prtz"},
        {flange_series(4),heating/"03-FLANGES/FL-EN1092-1-01-B1-PN16-04H-generated.prtz"},
        {gasket_series,heating/"04-GASKETS/GSK-EN1514-1-IBC-PN16-generated.prtz"}};
    workspace::Workspace live;
    kernel::OcctKernel engine;
    assembly::FrameDefinition frame;
    frame.id=kernel::make_stable_id();frame.route.emplace();
    const Point a{50,20,7},z=unit({1,1,-1});
    Line line{{"","","s","a"},a,add(a,mul(z,500.)),"p","q"};
    auto layout=prepare(std::array{line});
    Draft draft(frame);draft.defaults={{stock,60.3,60.3}};draft.selected={"s"};
    draft.restore(layout);draft.remember(layout);
    const auto members=solve(layout,draft.defaults,draft.edits);
    int errors=0;
    auto input=draft.definition(layout,members,errors);
    check(!errors,"Missing pipe for flange set");
    auto& set=input.route->flange_sets.emplace_back();
    set.run=input.positions.front().occurrence;set.endpoint="q";set.drilling=4;
    set.station_mm=200.;set.installed_mm=2.5;set.roll_degrees=42.;set.insertion_mm={4.,7.};
    for(auto& id:set.occurrences)id=kernel::make_stable_id();
    Output output;
    check(prepare_route(live,file,engine,doc,input,paths,members,output),"Flange set not generated");
    output.committed=true;
    check(doc.components.size()==5,"Three fitting layers and two pipes expected");
    const auto& route=doc.frames.front();
    const auto& pieces=route.positions;
    near(pieces[0].reach[0]+pieces[0].reach[1],300.-21.25+7.);
    near(pieces[1].reach[0]+pieces[1].reach[1],200.-21.25+4.);
    doc.save(file);
    auto reopened=assembly::AssemblyDocument::load(file,native_source_resolver(live));
    check(reopened.frames==doc.frames,"Lost flange definition");
    assembly::FrameDefinition query;
    auto& selected=query.route.emplace().included;
    selected.assign(set.occurrences.begin(),set.occurrences.end());
    const auto seats=fixed_fittings(live,reopened,query);
    const auto& near_end=seats.at(selected[0]);const auto& far_end=seats.at(selected[2]);
    const auto& gasket=seats.at(selected[1]);
    near(dot(sub(near_end[0].point,a),z),321.25);
    near(dot(sub(far_end[0].point,a),z),278.75);
    for(int i:{0,1}){
        const auto& face=i?far_end[1]:near_end[1];
        const auto delta=sub(face.point,gasket[i].point);
        near(dot(delta,delta),0.);near(dot(face.outward,gasket[i].outward),-1.);
    }
    near(dot(near_end[1].clocking.value(),far_end[1].clocking.value()),1.);
    const auto count=kernel::body_calculation_count.load();
    Output noop;
    check(!prepare_route(live,file,engine,reopened,input,paths,members,noop)&&noop.created.empty()&&
          kernel::body_calculation_count.load()==count,"Recalculated unchanged flange set");
    set.station_mm=10.;
    bool failed=false;
    try{prepare_route(live,file,engine,reopened,input,paths,members,noop);}
    catch(const FittingClearanceError&){failed=true;}
    check(failed&&noop.created.empty()&&reopened.frames==doc.frames,"End collision accepted");
    // A separate occurrence of a real two-port component, at an arbitrary
    // initial pose, stands in for a user's own inline valve or spool.
    const auto station_file=directory/"Station.asmz";
    auto station_doc=assembly::AssemblyDocument::create_default();
    auto accessory=*reopened.find_occurrence(selected[1]);
    accessory.occurrence_id=kernel::make_stable_id();
    accessory.placement={400.,100.,37.,13.,52.,87.};
    station_doc.components.push_back(accessory);
    station_doc.synchronize_history();
    station_doc.save(station_file);
    auto request=input;
    request.route->flange_sets.clear();
    const auto& id=accessory.occurrence_id;
    const auto local=station_ports(live,station_doc,request.id,id);
    request.route->included={id};
    auto& target=request.route->stations.emplace_back(assembly::RouteStation{
        request.positions.front().occurrence,"q",id,local.names[1],local.names[0],130.,63.});
    const auto initial=station_doc;
    Output station_output;
    check(prepare_route(live,station_file,engine,station_doc,request,paths,members,station_output),"Station not created");
    station_output.committed=true;
    check(station_doc.components.size()==3,"Missing stock either side of custom fitting");
    assembly::FrameDefinition only;
    only.route.emplace().included={id};
    const auto actual=fixed_fittings(live,station_doc,only).at(id);
    const auto middle=mul(add(actual[0].point,actual[1].point),.5);
    const auto difference=sub(middle,add(a,mul(z,370.)));
    near(dot(difference,difference),0.);
    near(dot(actual[1].outward,z),1.);
    near(dot(actual[0].outward,z),-1.);
    const auto stationary=station_doc.find_occurrence(id)->placement;
    station_doc.save(station_file);
    auto again=assembly::AssemblyDocument::load(station_file,native_source_resolver(live));
    check(again.frames==station_doc.frames&&again.find_occurrence(id)->placement==stationary,"Station save/reopen");
    auto malformed=again.serialized();
    malformed["format_version"]=83;
    bool invalid=false;
    try{(void)assembly::AssemblyDocument::from_serialized(malformed);}catch(const std::exception&){invalid=true;}
    check(invalid,"New station accepted in an older Assembly");
    const auto ncalc=kernel::body_calculation_count.load();
    Output no_change;
    check(!prepare_route(live,station_file,engine,again,request,paths,members,no_change)&&
          no_change.created.empty()&&kernel::body_calculation_count.load()==ncalc,"Unchanged fitting regenerated");
    auto swapped=request.positions.front();
    std::swap(swapped.first_point,swapped.last_point);std::swap(swapped.first,swapped.last);
    auto reversed=members.front();
    reversed.tangent=mul(reversed.tangent,-1.);
    std::swap(reversed.reach_mm[0],reversed.reach_mm[1]);
    const auto reverse=locate_station(target,swapped,reversed,local,0);
    for(int j:{0,1}){
        const auto diff=sub(reverse.seats[j].point,actual[j].point);
        near(dot(diff,diff),0.);
        near(dot(reverse.seats[j].outward,actual[j].outward),1.);
    }
    target.station_mm=0.;
    failed=false;
    try{prepare_route(live,station_file,engine,again,request,paths,members,no_change);}
    catch(const FittingClearanceError&){failed=true;}
    check(failed&&again.find_occurrence(id)->placement==stationary&&no_change.created.empty(),"Invalid station moved component");
    target.station_mm=130.;target.near_port="lost";
    failed=false;
    try{prepare_route(live,station_file,engine,again,request,paths,members,no_change);}
    catch(const std::exception&){failed=true;}
    check(failed&&again.find_occurrence(id)->placement==stationary,"Missing named port moved component");
    workspace::Workspace session;
    session.add_assembly(initial,station_file);
    auto& state=session.open_assembly(initial.document_id)->session;
    state.commit(station_doc);
    check(state.undo()&&state.document().find_occurrence(id)->placement==accessory.placement&&
          state.redo()&&state.document().find_occurrence(id)->placement==stationary,"Station Undo/Redo");
}


void route_tee_bores(const std::filesystem::path& directory){
    using namespace workspace::frame;
    const auto factory=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/08-TUBES/02-SEAMLESS/PT-EN10216-1-generated.prtz");
    const std::string stock="PT-EN10216-1 60.3x2.9",small="PT-EN10216-1 42.4x2.6";
    const StockPaths paths{{stock,factory},{small,factory}};
    const Point a{0,0,0},b{400,0,0},c{150,0,0};
    kernel::OcctKernel engine;
    for(int test=0;test<6;++test){
        const auto angle=(test%2?60.:90.)*std::numbers::pi/180.;
        const auto side=test%2?-1.:1.;
        const Point d{c.x+230.*std::cos(angle),side*230.*std::sin(angle),0};
        std::array lines{Line{{"","","s","a"},a,b,"p","q"},Line{{"","","s","b"},c,d,"r","s"}};
        if(test%2)std::swap(lines[1].a,lines[1].b);
        auto layout=prepare(lines,true);
        assembly::FrameDefinition frame;
        frame.id=kernel::make_stable_id();frame.route.emplace();
        Draft draft(frame);draft.selected={"s"};draft.defaults={{stock,60.3,60.3}};
        const double roll=test<2?0.:test<4?35.:90.;
        draft.defaults.set_angle(roll);
        draft.restore(layout);draft.remember(layout);
        draft.edits[solve(layout,draft.defaults)[1].position]=Settings{{small,42.4,42.4}};
        draft.remember(layout);
        const auto members=solve(layout,draft.defaults,draft.edits);
        int errors=0;
        auto input=draft.definition(layout,members,errors);
        check(!errors,"Tee input");
        const auto stock_range=[](const Section&){return StockLimits{};};
        check(divide_route(input,members,nullptr,stock_range).pieces.at(0).openings.empty(),"Legacy tee pierced");
        input.route->open_tees=true;
        const auto plan=divide_route(input,members,nullptr,stock_range);
        check(plan.pieces.at(0).openings.size()==1&&plan.pieces.at(1).openings.empty(),"Tee host");
        near(plan.pieces[0].openings.front().radius,18.6);
        if(test==0){
            auto split=divide_route(input,members,nullptr,[](const Section&){return StockLimits{0.,225.};});
            check(split.pieces.size()==4&&split.pieces[0].openings.size()==1&&
                  split.pieces[1].openings.empty(),"Tee not attached to matching stock piece");
            near(split.pieces[0].openings.front().station,37.5);
            bool rejected=false;
            try{(void)divide_route(input,members,nullptr,[](const Section&){return StockLimits{0.,150.};});}
            catch(const std::runtime_error& ex){rejected=std::string_view(ex.what())=="Invalid tee opening.";}
            check(rejected,"Tee allowed to straddle stock split");
        }
        const auto file=directory/("Tee"+std::to_string(test)+".asmz");
        auto doc=assembly::AssemblyDocument::create_default();doc.save(file);
        workspace::Workspace live;
        Output output;
        check(prepare_route(live,file,engine,doc,input,paths,members,output),"Tee generation");
        output.committed=true;doc.save(file);
        auto reopened=assembly::AssemblyDocument::load(file,native_source_resolver(live));
        check(reopened.frames==doc.frames&&reopened.frames.front().route->open_tees,"Tee reopen");
        const auto* rail=doc.find_occurrence(doc.frames.front().positions.front().occurrence);
        check(rail&&rail->calculated_source->volume>0.,"No rail result");
        const auto shape=kernel::read_calculated_body_shape(rail->calculated_source.get());
        const auto r=roll*std::numbers::pi/180.;
        const double across=side*28.7*members[0].transverse.y;
        const auto state=[&](double t,double z){
            BRepClass3d_SolidClassifier solid(shape,gp_Pnt(t*std::sin(r),t*std::cos(r),z),1.e-7);
            return solid.State();
        };
        const double axis=-50.+28.7/std::tan(angle);
        const double bound=18.6/std::sin(angle);
        check(state(-across,-50.)==TopAbs_IN,"Opposite wall pierced");
        check(state(across,axis)==TopAbs_OUT,"Branch center closed");
        for(double direction:{-1.,1.}){
            check(state(across,axis+direction*(bound-.01))==TopAbs_OUT,"Branch undersized");
            check(state(across,axis+direction*(bound+.01))==TopAbs_IN,"Branch oversized");
        }
        const auto count=kernel::body_calculation_count.load();
        Output unchanged;
        check(!prepare_route(live,file,engine,reopened,input,paths,members,unchanged)&&
            count==kernel::body_calculation_count.load(),"Tee regenerated unchanged");
    }
    std::cout<<"Tee bores, roll, angled branch, opposite wall and reopen passed\n";
}

void spatial_tube_ends(const std::filesystem::path& directory){
    using namespace workspace::frame;
    using namespace kernel::sheet_material;
    const auto root=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES");
    const auto factory=root/"15-SEMI-FINISHED/08-TUBES/02-SEAMLESS/PT-EN10216-1-generated.prtz";
    const std::string stock="PT-EN10216-1 60.3x2.9";
    const StockPaths paths{{stock,factory},
        {elbow_series,root/"12-PIPES-VALVES/01-HEATING/02-ELBOWS/ELB-EN10253-1-3D-generated.prtz"}};
    const Point a{0,0,0},b{400,0,0},c{400,500,0},d{400,500,300};
    const std::array lines{Line{{"","","s","a"},a,b,"p","q"},
        Line{{"","","s","b"},b,c,"r","s"},Line{{"","","s","c"},c,d,"t","u"}};
    const auto base=document::PartDocument::load(factory);
    kernel::OcctKernel engine;
    auto layout=prepare(lines,true);
    for(double deg:{0.,35.,90.}){
        Settings tube{{stock,60.3,60.3}};
        tube.set_angle(deg);
        const auto m=solve(layout,tube)[1];
        const auto item=make_member(engine,base,factory,directory/("Spatial"+std::to_string(int(deg))+".prtz"),m);
        const auto& actual=item.calculated_source;
        near(actual->volume/(500.*std::numbers::pi*(60.3-2.9)*2.9),1.);
        const auto rad=deg*std::numbers::pi/180.;
        const Point x{-std::sin(rad),0,-std::cos(rad)},y{-std::cos(rad),0,std::sin(rad)},z{0,1,0};
        const auto vector=[&](Point p){return add(add(mul(x,p.x),mul(y,p.y)),mul(z,p.z));};
        bool left=false,right=false;
        for(const auto& f:actual->mesh.triangle_references){
            if(!f.surface||f.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
            const auto v=vector(f.surface->axis),o=add(m.midpoint,vector(f.surface->origin));
            const bool start=o.y<250.;
            const auto n=unit(start?Point{1,1,0}:Point{0,1,1});
            if(std::abs(std::abs(dot(n,v))-1.)>1.e-7)
                std::cerr<<deg<<" normal "<<v.x<<" "<<v.y<<" "<<v.z<<" location "<<o.x<<" "<<o.y<<" "<<o.z<<" "<<f.semantic_key<<"\n";
            near(std::abs(dot(n,v)),1.);
            near(dot(n,sub(o,start?b:c)),0.);
            (start?left:right)=true;
        }
        check(left&&right,"Both non-coplanar end faces must be present");
    }
    const auto file=directory/"SpatialRoute.asmz";
    auto doc=assembly::AssemblyDocument::create_default();
    doc.save(file);
    assembly::FrameDefinition frame;
    frame.id=kernel::make_stable_id();frame.route.emplace();
    Draft draft(frame);draft.defaults={{stock,60.3,60.3}};draft.selected={"s"};
    draft.restore(layout);draft.remember(layout);
    const auto members=solve(layout,draft.defaults,draft.edits);
    int errors=0;
    auto input=draft.definition(layout,members,errors);
    check(!errors,"Spatial tube layout");
    auto& p=input.positions;
    input.route->elbows.push_back({{p[0].occurrence+"/q",p[1].occurrence+"/r"},kernel::make_stable_id()});
    input.route->elbows.push_back({{p[1].occurrence+"/s",p[2].occurrence+"/t"},kernel::make_stable_id()});
    workspace::Workspace live;
    Output output;
    check(prepare_route(live,file,engine,doc,input,paths,members,output),"Spatial bends");
    output.committed=true;
    doc.save(file);
    const auto reopened=assembly::AssemblyDocument::load(file,native_source_resolver(live));
    check(reopened.frames==doc.frames&&reopened.components.size()==5,"Spatial route reopen");
    const auto& middle=reopened.frames.front().positions[1];
    near(middle.reach[0]+middle.reach[1],348.);
    near(middle.slope[0],0.);near(middle.slope[1],0.);
    std::cout<<"Spatial end planes, rolls, elbow seats and reopen passed\n";
}

void spline_tube_run(const std::filesystem::path& directory){
    using namespace workspace::frame;
    using namespace kernel::sheet_material;
    const auto factory=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/08-TUBES/02-SEAMLESS/PT-EN10216-1-generated.prtz");
    const std::string stock="PT-EN10216-1 60.3x2.9";
    const StockPaths paths{{stock,factory}};
    const auto file=directory/"SplineRoute.asmz";
    auto doc=assembly::AssemblyDocument::create_default();
    auto path=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
    path.curve_type=document::Curve3DType::InterpolatingSpline;
    path.origin={20.,35.,70.};path.rotation={20.,40.,35.};
    for(auto p:{Point{0,0,0},Point{0,30,320},Point{80,50,680},Point{0,0,1020}}){
        auto child=document::PartDocument::create_construction(document::ConstructionKind::Point);
        child.parent_construction_id=path.id;
        child.origin=p;
        path.curve_points.push_back(child);
    }
    path.curve_points.front().curve_tangent_enabled=true;
    path.curve_points.front().curve_tangent=document::Curve3DTangentMode::PositiveZ;
    doc.constructions.push_back(path);
    doc.synchronize_history();
    doc.save(file);
    assembly::FrameDefinition frame;
    frame.id=kernel::make_stable_id();frame.route.emplace();frame.route->maximum_mm=100.;
    workspace::Workspace live;
    kernel::OcctKernel engine;
    auto build=[&](bool changed){
        std::vector<SketchSource> sources;
        append_route_sources(sources,doc);
        check(sources.size()==1&&sources.front().lines.size()==1,"Expected one continuous spline");
        auto layout=prepare(sources.front().lines,true);
        Draft draft(doc.frames.empty()?frame:route_input(doc.frames.front()));
        draft.defaults={{stock,60.3,60.3}};draft.selected={path.id};
        draft.restore(layout);draft.remember(layout);
        const auto members=solve(layout,draft.defaults,draft.edits);
        int errors=0;
        auto input=draft.definition(layout,members,errors);
        check(!errors&&members.size()==1&&members.front().spline,"Spline layout");
        const auto& spline=*members.front().spline;
        check(spline.length>1020.&&spline.length<1200.,"Spline was replaced by a chord");
        Output output;
        check(prepare_route(live,file,engine,doc,input,paths,members,output)==changed,"Spline reuse");
        save_frame_output(doc,file,output);
        check(doc.components.size()==1,"Spline must ignore max stock length");
        const auto& tube=doc.components.front();
        check(tube.placement==spline_placement(spline),"Spline 3D placement");
        const auto part=document::PartDocument::load(tube.source_path);
        check(part.history.size()==1&&same_spline(*spline.path,part.history.front().sweep3d.path),"Exact path not saved");
        check(std::abs(tube.calculated_source->volume/(spline.length*std::numbers::pi*57.4*2.9)-1.)<1.e-4,"Spline wall volume");
        const auto ports=document::RelationProgram(part.relations).routing_ports();
        check(ports.size()==2,"Spline ports");
        const auto route=document::curve3d_route(part.history.front().sweep3d.path);
        for(int i:{0,1}){
            const auto port=workspace::resolve_routing_port(ports[i],tube.calculated_source->mesh.original_references);
            check(bool(port),"Missing spline seat");
            const auto& span=i?route.segments.back():route.segments.front();
            const auto& c=span.bezier_control_points;
            const auto tangent=i?unit(sub(c[3],c[2])):unit(sub(c[0],c[1]));
            near(dot(tangent,port->outward),1.);
            check(spline_detail::distance(port->point,i?span.end:span.start)<1.e-5,"Bad spline port location");
        }
    };
    build(true);
    const auto first=doc.components.front().source_path;
    const auto occurrence=doc.components.front().occurrence_id;
    build(false);
    doc.constructions.front().curve_points[2].origin.x*=-1.;
    build(true);
    check(first==doc.components.front().source_path&&doc.components.front().occurrence_id==occurrence,"Spline shape or identity was stale");
    doc.save(file);
    auto reopened=assembly::AssemblyDocument::load(file,native_source_resolver(live));
    check(reopened.frames==doc.frames&&reopened.components.size()==1,"Spline route reopen");
    std::cout<<"Spline ports, shape edit at constant length and reopen passed\n";
}
