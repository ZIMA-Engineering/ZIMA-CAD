void assembled_sets(const std::filesystem::path& directory){
    namespace cs=workspace::component_set;
    namespace fs=std::filesystem;
    const auto base=fs::absolute("config/lib/02-ENGINEERING-TABLES/05-FASTENERS");
    const auto washer=base/"06-WASHERS/01-HEXAGON/FW-ISO7089-M010.0.prtz";
    const auto nut=base/"05-NUTS/01-HEXAGON/01-TYPE1-AB/HN-ISO4032-M10.0.prtz";
    const auto bolt=base/"04-SCREWS/01-HEX-HEAD/03-FULL-AB/HHS-ISO4017-M10x040.prtz";
    kernel::OcctKernel engine;
    workspace::Workspace live;
    live.part_write_error=[base](const fs::path& path)->std::string{
        return path.lexically_normal().generic_string().starts_with(base.generic_string()+"/")?"Read only":"";
    };
    auto model=cs::Assembly::create_default();
    const auto owner=model.document_id;
    const auto file=directory/"sets.asmz";
    model.save(file);
    live.add_assembly(std::move(model),file);
    const auto w=cs::load(live,washer);
    const auto b=cs::load(live,bolt);
    const auto n=cs::load(live,nut);
    {
        const auto generated=cs::load(live,washer.parent_path()/"FW-ISO7090-generated.prtz");
        auto sizes=cs::washer_rows(live,generated);
        const auto* ten=cs::match_washer(sizes,10.5,{});
        check(ten&&ten->nominal==10.&&ten->thickness==2.,"Wrong clearance washer dimensions");
        const auto* eight=cs::match_washer(sizes,8.4,{});
        check(eight&&eight->nominal==8.,"Changed clearance retained the wrong washer");
        check(cs::match_washer(sizes,8.4,cs::Size{10.,1.5})==ten,"Read a thread core as clearance");
        check(!cs::match_washer(sizes,10.49,{})&&!cs::match_washer(sizes,{},{}),"Guessed a washer diameter");
        sizes.push_back(*ten);
        check(!cs::match_washer(sizes,10.5,{}),"Guessed between two washer rows");
        check(cs::washer_rows(live,b).empty(),"Screw exposed washer choices");
    }
    const auto choices=cs::options(live,b);
    check(!choices.empty(),"No Family rows from SET_LENGTH");
    std::array<std::string,3> ids;
    for(auto& id:ids)id=live.insert_open_part(owner,w,"Plate");
    live.activate(owner);live.display_top_level(owner);
    auto& session=live.open_assembly(owner)->session;
    auto current=session.document();
    current.find_occurrence(ids[1])->placement.x=50.;
    current.find_occurrence(ids[2])->placement.y=65.;
    session.commit(std::move(current));
    const auto ports=document::RelationProgram(live.open_part(w)->session.document().relations).routing_ports();
    auto refs=[&](int i){return workspace::occurrence_port(ports[1],assembly::InstancePath{}.child(ids[i])).references;};
    cs::Set set;
    set.id=kernel::make_stable_id();set.name="Joint";set.grip_mm=20.;
    set.supports[0]=refs(0)[0];set.supports[1]=refs(0)[1];
    cs::Sources sources;
    const auto add=[&](int side,const auto& path,const auto& generic,bool automatic=false){
        auto& item=set.sides[side].emplace_back();
        item.occurrence=kernel::make_stable_id();item.automatic_length=automatic;
        sources.emplace(item.occurrence,cs::Source{path,generic});
    };
    add(0,washer,w);add(0,bolt,b,true);add(1,washer,w);add(1,nut,n);
    workspace::ModelingConfirmation confirmation;
    cs::publish(live,engine,owner,set,sources,{},confirmation);
    const auto first=session.document();
    check(first.component_sets.size()==1&&first.components.size()==7,"Missing stack");
    const auto& layer=set.sides[0][1].occurrence;
    const auto* screw=first.find_occurrence(layer);
    const auto choice=std::ranges::find(choices,cs::source_of(*screw).row,&cs::Option::row);
    check(choice!=choices.end(),"Screw row link missing");
    near(choice->length,35.);
    const auto placed=cs::calculate(live,first,set);
    near(placed.seat.length,20.);near(*placed.seat.bore,10.5);
    near(screw->placement.z,4.);
    near(first.find_occurrence(set.sides[1][1].occurrence)->placement.z,-20.);
    check(session.undo()&&session.document().components.size()==3&&session.document().component_sets.empty()&&
          session.redo()&&session.document().component_sets==first.component_sets,"Set was not one transaction");
    auto clone=cs::copy_of(set,refs(1)[1]);
    cs::publish(live,engine,owner,clone,{},{refs(2)[1]},confirmation);
    const auto& all=session.document();
    check(all.component_sets.size()==3&&all.components.size()==15,"Copy all");
    const auto second_id=all.component_sets[1].sides[0][1].occurrence;
    const auto third_id=all.component_sets[2].sides[0][1].occurrence;
    near(all.find_occurrence(second_id)->placement.x,50.);
    near(all.find_occurrence(third_id)->placement.y,65.);
    bool duplicate=false;
    try{cs::publish(live,engine,owner,cs::copy_of(set,refs(2)[1]),{},{},confirmation);}
    catch(const std::runtime_error&){duplicate=true;}
    check(duplicate&&session.document().components.size()==15,"Duplicated an occupied hole");
    all.save(file);
    workspace::Workspace cold;
    cold.part_write_error=live.part_write_error;
    auto loaded=cs::Assembly::load(file,workspace::native_source_resolver(cold));
    check(loaded.component_sets==all.component_sets,"Set links changed on reopen");
    auto invalid=loaded.serialized();invalid["format_version"]=83;
    bool rejected=false;
    try{(void)cs::Assembly::from_serialized(invalid);}catch(const std::exception&){rejected=true;}
    check(rejected,"Sets injected into old snapshot");
    auto original=loaded.component_sets[0].supports[1];
    loaded.component_sets[0].supports[1].semantic_key="gone";
    auto previous=loaded.find_occurrence(layer)->placement;
    check(cs::regenerate(live,engine,loaded)&&loaded.component_sets[0].unresolved&&
        loaded.find_occurrence(layer)->placement==previous,"Lost bore changed placement");
    loaded.component_sets[0].supports[1]=original;
    loaded.find_occurrence(ids[0])->placement.x=11.;
    check(cs::regenerate(live,engine,loaded)&&!loaded.component_sets[0].unresolved,"Bore repair");
    near(loaded.find_occurrence(layer)->placement.x,11.);
    near(loaded.find_occurrence(second_id)->placement.x,50.);
    const auto initial_row=cs::source_of(*loaded.find_occurrence(layer)).row;
    loaded.component_sets[0].grip_mm=30.;
    check(cs::regenerate(live,engine,loaded)&&!loaded.component_sets[0].unresolved,"Auto-length regeneration failed");
    auto row=cs::source_of(*loaded.find_occurrence(layer)).row;
    auto match=std::ranges::find(choices,row,&cs::Option::row);
    check(match!=choices.end()&&row!=initial_row,"Old screw after grip change");
    near(match->length,45.);
    check(cs::source_of(*loaded.find_occurrence(second_id)).row==initial_row,"Changed another grip");
    check(!cs::regenerate(live,engine,loaded),"Unchanged regeneration mutated a set");
    loaded.component_sets[0].grip_mm=10000.;
    check(cs::regenerate(live,engine,loaded)&&loaded.component_sets[0].unresolved&&
          cs::source_of(*loaded.find_occurrence(layer)).row==row,"Unavailable length lost valid row");
    loaded.component_sets[0].grip_mm=20.;
    check(cs::regenerate(live,engine,loaded)&&!loaded.component_sets[0].unresolved&&
          cs::source_of(*loaded.find_occurrence(layer)).row==initial_row,"Grip repair failed");
    document::PartDocument host=document::PartDocument::create_default();
    auto& hole=host.history.emplace_back();
    hole.id="seat";hole.feature_id="drill";hole.feature_kind=document::FeatureKind::Hole;
    check(!cs::bore_thread(host,hole.id),"Plain hole identified as thread");
    hole.hole.thread_enabled=true;hole.hole.type=document::HoleType::MetricThread;
    hole.hole.thread_nominal_diameter=10.;hole.hole.thread_pitch=1.25;
    check(cs::bore_thread(host,hole.feature_id)==cs::Size{10.,1.25},"Lost fine pitch");
    hole.feature_kind=document::FeatureKind::Thread;hole.thread.enabled=true;
    check(cs::bore_thread(host,hole.id)==cs::Size{10.,1.5},"Native thread not recognized");
    hole.thread.left_hand=true;
    bool incompatible=false;
    try{(void)cs::bore_thread(host,hole.id);}catch(const std::runtime_error&){incompatible=true;}
    check(incompatible,"Left-hand seat accepted a standard right-hand bolt");
    auto changed=set;
    auto spacer=changed.sides[0].front();
    spacer.occurrence=kernel::make_stable_id();
    changed.sides[0].insert(changed.sides[0].begin(),spacer);
    cs::Sources custom{{spacer.occurrence,cs::Source{washer,w,"",true}}};
    cs::publish(live,engine,owner,changed,custom,{},confirmation);
    const auto expanded=session.document();
    const auto* independent=expanded.find_occurrence(spacer.occurrence);
    check(independent&&independent->source_document_id!=w&&independent->source_path.parent_path()==file.parent_path()&&
          fs::exists(independent->source_path),"No independent project copy");
    check(expanded.component_sets[1].sides[0][2].occurrence==second_id&&
          expanded.component_sets[2].sides[0][2].occurrence==third_id,"Linked screw identity changed");
    near(expanded.find_occurrence(second_id)->placement.z,6.);
    cs::publish(live,engine,owner,set,{}, {},confirmation);
    check(session.document().components.size()==15&&session.document().component_sets[1].sides[0][1].occurrence==second_id,
          "Removing a linked spacer reassigned the screw");
    check(session.undo()&&session.document().component_sets==expanded.component_sets&&session.redo()&&
          session.document().components.size()==15,"Linked edit Undo/Redo");
    const auto generation=session.data_generation();
    cs::publish(live,engine,owner,set,{}, {},confirmation);
    check(session.data_generation()==generation,"Unchanged set edited the workspace");
    cs::detach(loaded,clone.id,false);
    check(loaded.component_sets[1].master.empty()&&loaded.component_sets[2].master==set.id,"Detached wrong copy");
    cs::dissolve(loaded,clone.id);
    check(loaded.component_sets.size()==2&&!loaded.find_occurrence(second_id)->grounded,"Dissolve");
    cs::detach(loaded,set.id,true);
    check(loaded.component_sets[1].master.empty(),"Group detach");
    std::cout<<"Assembly set ports, M10 grip, two copies, failure, repair and detach passed"<<std::endl;
}
