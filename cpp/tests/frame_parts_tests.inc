// Optional inventory check on the real table Parts. Never save a catalogue file.
void catalogue_stock(){
    const std::filesystem::path root="config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED";
    kernel::OcctKernel engine;
    std::size_t count=0,errors=0;
    for(const auto& item:std::filesystem::recursive_directory_iterator(root)){
        if(item.path().extension()!=".prtz"||item.path().lexically_relative(root).begin()->string()=="01-SHEETS")continue;
        try{
            auto part=document::PartDocument::load(item.path());
            const auto nominal=std::stod(part.user_parameters.at("L"));
            check(nominal>0.,"Empty nominal length");
            const auto inputs=document::catalogue_inputs(part.relations);
            if(item.path().lexically_relative(root).begin()->string()=="17-RAILS")
                check(inputs.empty(),"Rail acquired a stock length input");
            else {
                check(inputs.size()==1&&inputs[0].name=="L"&&inputs[0].minimum==1&&inputs[0].maximum==6000&&
                    inputs[0].increment==1,"Missing catalogue length range");
                const auto block=workspace::frame::catalogue_length_rules(part,part.history.back().id);
                check(part.relations.find(block)!=std::string::npos,"Wrong symmetric length binding");
            }
            const auto result=engine.evaluate_history(part.kernel_operations());
            part.relations="L = model.stock_length";
            const auto values=workspace::part_relation_values(part,result);
            check(values.contains("model.stock_length"),"Unavailable length");
            near(values.at("model.stock_length"),nominal);
            ++count;
        }catch(const std::exception& e){
            ++errors;std::cerr<<item.path().filename()<<": "<<e.what()<<std::endl;
        }
    }
    std::cout<<"Catalogue stock lengths: "<<count<<" passed, "<<errors<<" failed"<<std::endl;
    check(count>0&&!errors,"Stock length inventory failed");
}
void frame_family(assembly::AssemblyDocument base,const std::filesystem::path& file,const kernel::OcctKernel& engine){
    const auto id=base.document_id;
    const auto group=base.frames.front().id;
    const auto pieces=base.frames.front().positions;
    const auto manual=pieces[1].occurrence;
    base.find_occurrence(manual)->suppressed=true;
    // A second occurrence of the very same Part lives outside the frame.
    auto other=*base.find_occurrence(pieces[0].occurrence);
    other.occurrence_id=kernel::make_stable_id();
    other.name="Other";
    base.components.push_back(other);
    base.save(file);
    workspace::Workspace ws;
    ws.add_assembly(base,file);
    const auto doc=[&](const std::string& key)->const auto&{return ws.open_assembly(key)->session.document();};
    document::FamilyTable table;
    table.columns={"Group","Piece"};
    table.bindings["Group"]={"frame",group,{}};
    table.bindings["Piece"]={"component",pieces[2].occurrence,{}};
    table.instances={{"With",{{"Group","yes"}}},{"Without",{{"Group","no"},{"Piece","yes"}}},{"Default",{}}};
    auto missing=table;missing.bindings["Group"].owner_id=other.occurrence_id;
    bool refused=false;
    try{(void)workspace::set_family_table(ws,id,missing);}catch(const std::invalid_argument&){refused=true;}
    check(refused,"Frame binding accepted an occurrence");
    check(workspace::set_family_table(ws,id,table),"Frame Family Table did not commit");
    const auto count=kernel::body_calculation_count.load();
    const auto on=workspace::open_family_instance(ws,engine,id,"With");
    const auto off=workspace::open_family_instance(ws,engine,id,"Without");
    const auto inherit=workspace::open_family_instance(ws,engine,id,"Default");
    const auto verify=[&](const std::string& key,bool disabled){
        const auto& model=doc(key);
        check(model.frames==base.frames&&!model.find_occurrence(other.occurrence_id)->suppressed,"Leaked group suppression");
        for(const auto& p:pieces){
            const auto* c=model.find_occurrence(p.occurrence);
            check(c&&c->suppressed==(disabled||p.occurrence==manual)&&
                c->source_path==base.find_occurrence(p.occurrence)->source_path,"Wrong frame variant flags or files");
        }
        const auto expected=disabled?1u:pieces.size();
        check(workspace::assembly_fem_source_candidates(ws,key).size()==expected,"Frame FEM eligibility mismatch");
        double n=0.;
        for(const auto& row:workspace::build_bom_rows_for_source(key,file,&ws))n+=row.quantity;
        near(n,double(expected));
    };
    verify(id,false);verify(on,false);verify(off,true);verify(inherit,false);
    check(kernel::body_calculation_count.load()==count,"Frame variant regenerated stock");
    auto edited=doc(off);
    edited.find_occurrence(other.occurrence_id)->name="Outside";
    ws.open_assembly(off)->session.commit(std::move(edited));
    verify(id,false);verify(on,false);verify(off,true);
    auto values=workspace::family_table(ws,id);
    check(values.instances.at(1).values.at("Piece")=="yes","Masked piece override was lost");
    values.instances.at(1).values["Group"]="yes";
    check(workspace::set_family_table(ws,id,values),"Frame activation did not commit");
    verify(off,false);
    check(workspace::step_document_history(ws,id,workspace::HistoryDirection::Undo),"Frame Family Undo");
    verify(off,true);
    check(workspace::step_document_history(ws,id,workspace::HistoryDirection::Redo),"Frame Family Redo");
    verify(off,false);
    check(workspace::step_document_history(ws,id,workspace::HistoryDirection::Undo),"Frame Family repeat Undo");
    doc(id).save(file);
    for(const auto& key:{on,off}){
        const auto cold=workspace::read_family_assembly(nullptr,file,key,false);
        check(cold.frames==base.frames&&cold.find_occurrence(manual)->suppressed&&
              cold.find_occurrence(pieces.front().occurrence)->suppressed==(key==off),"Cold frame variant mismatch");
        double n=0.;
        for(const auto& row:workspace::build_bom_rows_for_source(key,file,nullptr))n+=row.quantity;
        near(n,key==off?1.:double(pieces.size()));
    }
    auto invalid=doc(id);invalid.frames.clear();refused=false;
    try{ws.open_assembly(id)->session.commit(std::move(invalid));}catch(const std::invalid_argument&){refused=true;}
    check(refused&&doc(id).frames==base.frames,"Removed frame bound to a Family column");
    std::cout<<"Whole frame variants, divided stock, manual suppression, FEM, BOM, Undo/Redo and reopen passed"<<std::endl;
}
// Exercise the same linked document publication as the desktop. Reading the
// Part directly from disk before Save must still return its previous shape.
void save_frame_output(assembly::AssemblyDocument& doc,const std::filesystem::path& file,
        workspace::frame::Output& output){
    if(output.updates.empty()){output.committed=true;return;}
    workspace::Workspace live;
    const auto id=doc.document_id;
    live.add_assembly(doc,file);
    output.commit(live,*live.open_assembly(id),doc);
    const auto saved=workspace::prepare_document_save(live,id,file).write();
    check(workspace::complete_document_save(live,saved),"Generated Part save did not complete");
    doc=live.open_assembly(id)->session.document();
    for(const auto& frame:doc.frames)for(const auto& p:frame.positions)
        check(p.source_stamp==workspace::frame::source_stamp(doc.find_occurrence(p.occurrence)->source_path),
            "Saved frame checkpoint stale");
}

void divided_frames(const std::filesystem::path& directory){
    using namespace workspace::frame;
    const auto src=std::filesystem::absolute("config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/16-HOLLOW-SECTIONS/02-RHS/RHS-EN10219-2-020x010x002-L200.prtz");
    const auto stamp=source_stamp(src);
    const auto file=directory/"divided.asmz";
    const StockPaths paths{{"RHS",src}};
    auto next=assembly::AssemblyDocument::create_default();
    next.save(file);
    workspace::Workspace live;
    kernel::OcctKernel engine;
    assembly::FrameDefinition previous;
    previous.id=kernel::make_stable_id();
    std::string first,second,arch;
    const auto before=std::chrono::steady_clock::now();
    {
        // A Tree edit changes no Sketch coordinates. The next explicit
        // regeneration still needs to replace the adjoining end cut.
        auto doc=next;
        const Line axes[]={{{"","","s","rail"},{-100,0,0},{100,0,0},"a","b"},
                           {{"","","s","post"},{0,0,0},{0,300,0},"c","d"}};
        const SourceLines sources{{Draft::key(axes[0]),&axes[0]},{Draft::key(axes[1]),&axes[1]}};
        auto g=prepare(axes);
        Draft draft(previous);
        draft.defaults={{"RHS",20.,10.}};draft.selected={"s"};
        draft.restore(g);draft.remember(g);
        const auto members=draft.solve_members(g);
        int errors=0;
        const auto input=draft.definition(g,members,errors);
        const auto rail=input.positions.front().occurrence,post=input.positions.back().occurrence;
        Output created;
        check(!errors&&prepare_frame(live,file,engine,doc,input,paths,members,created),"Tee creation failed");
        created.committed=true;
        const auto rail_path=doc.find_occurrence(rail)->source_path;
        const auto initial=assembly::physical_values(doc).at("model.mass");
        for(bool off:{true,false}){
            doc.find_occurrence(rail)->suppressed=off;
            Output update;
            check(refresh_frame(live,file,engine,doc,doc.frames.front(),sources,[&]()->const StockPaths&{return paths;},update),
                "Tree change ignored during frame regeneration");
            check(update.created.empty()&&update.updates.size()==1&&doc.find_occurrence(rail)->source_path==rail_path&&
                doc.find_occurrence(rail)->suppressed==off,"Suppression regenerated the wrong stock");
            save_frame_output(doc,file,update);
            const auto part=document::PartDocument::load(doc.find_occurrence(post)->source_path);
            near(std::stod(part.user_parameters.at("L")),off?300.:290.);
            near(assembly::physical_values(doc).at("model.mass"),initial*(off?300./490.:1.));
            doc.save(file);
            doc=assembly::AssemblyDocument::load(file);
            const auto rows=workspace::build_bom_rows_for_source(doc.document_id,file,nullptr);
            double length=0.;
            for(const auto& row:rows)length+=row.quantity*std::stod(row.parameters.at("L"));
            near(length,off?300.:490.);
            const auto count=kernel::body_calculation_count.load();
            Output idle;
            check(!refresh_frame(live,file,engine,doc,doc.frames.front(),sources,[&]()->const StockPaths&{return paths;},idle)&&
                idle.created.empty()&&kernel::body_calculation_count.load()==count,"Unchanged tee calculated material");
        }
        next.save(file);
    }
    for(const double length:{13200.,13200.,6750.5,6000.,12000.}){
        const double sweep=-2.5;
        Line lines[]={{{"","","s","bar"},{0,0,0},{length,0,0},"a","b"},
            {{"","","s","arc"},{4000,8000,0},{4000*std::cos(sweep),8000+4000*std::sin(sweep),0},"c","d",
                {{0,8000,0},{0,0,1},sweep}}};
        const SourceLines sources{{Draft::key(lines[0]),&lines[0]},{Draft::key(lines[1]),&lines[1]}};
        const auto count=kernel::body_calculation_count.load();
        Output output;
        if(first.empty()){
            auto layout=prepare(lines);
            Draft draft(previous);
            draft.defaults={{"RHS",20.,10.}};draft.selected={"s"};
            draft.restore(layout);draft.remember(layout);
            auto members=solve(layout,draft.defaults,draft.edits);
            int errors=0;
            auto input=draft.definition(layout,members,errors);
            input.division.emplace();
            check(!errors&&prepare_frame(live,file,engine,next,input,paths,members,output),"Initial frame division failed");
        }else{
            if(length==6000.){
                auto dependent=next;
                auto& mate=dependent.find_occurrence(arch)->placement_references.emplace_back();
                mate.target_reference.instance_path=assembly::InstancePath{}.child(second);
                Output pending;
                bool blocked=false;
                try{refresh_frame(live,file,engine,dependent,previous,sources,[&]()->const StockPaths&{return paths;},pending);}
                catch(const std::runtime_error& e){blocked=std::string_view(e.what())=="Frame source changed.";}
                check(blocked&&dependent.find_occurrence(second)&&pending.created.empty(),"Discarded a referenced stock piece");
            }
            const auto changed=refresh_frame(live,file,engine,next,previous,sources,[&]()->const StockPaths&{return paths;},output);
            if(length==13200.){
                check(!changed&&output.created.empty()&&kernel::body_calculation_count.load()==count,"Unchanged split regenerated");
                continue;
            }
            check(changed,"Split did not follow edited sketch");
        }
        save_frame_output(next,file,output);
        const auto& frame=next.frames.at(0);
        const auto n=std::size_t(std::ceil(length/6000.));
        check(frame.positions.size()==n+2&&next.components.size()==n+2&&frame.division->runs.size()==2,"Wrong stock count");
        if(first.empty()){
            first=frame.positions[0].occurrence;second=frame.positions[1].occurrence;arch=frame.positions[n].occurrence;
            frame_family(next,directory/"frame-variants.asmz",engine);
        }
        check(frame.positions[0].occurrence==first&&frame.positions[n].occurrence==arch,"Frame head identity changed");
        if(length==6750.5)check(frame.positions[1].occurrence==second,"Existing tail identity changed");
        double consumed=0.;
        for(std::size_t i=0;i<frame.positions.size();++i){
            const auto& p=frame.positions[i];
            const auto* part=next.find_occurrence(p.occurrence);
            check(part&&part->grounded&&part->placement_valid,"Invalid piece placement");
            auto model=document::PartDocument::load(part->source_path);
            const auto L=std::stod(model.user_parameters.at("L"));
            const double expected=i<n?std::min(6000.,length-consumed):i==n?6000.:4000.;
            near(L,expected);
            if(i<n){
                near(p.first.x,consumed);consumed+=expected;near(p.last.x,consumed);
            }else{
                near(p.arc.sweep,-expected/4000.);
                const auto angle=i==n?0.:-1.5;
                near(p.first.x,4000*std::cos(angle));near(p.first.y,8000+4000*std::sin(angle));
                near(p.last.x,4000*std::cos(angle+p.arc.sweep));near(p.last.y,8000+4000*std::sin(angle+p.arc.sweep));
            }
        }
        near(consumed,length);
        next.save(file);
        previous=frame;
        next=assembly::AssemblyDocument::load(file);
        check(next.frames.front()==previous,"Lost split on reopen");
        const auto rows=workspace::build_bom_rows_for_source(next.document_id,file,nullptr);
        double total=0.;
        for(const auto& row:rows)total+=row.quantity*std::stod(row.parameters.at("L"));
        near(total,length+10000.);
    }
    check(stamp==source_stamp(src),"Changed the catalogue profile");
    std::cout<<"Frame division, edits, BOM and reopen passed in "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count()<<" s"<<std::endl;
}
void member_parts(const std::filesystem::path& directory){
    using namespace workspace::frame;
    const auto src=std::filesystem::path("config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/16-HOLLOW-SECTIONS")/
        "02-RHS/RHS-EN10219-2-020x010x002-L200.prtz";
    const auto stamp=source_stamp(src);
    const auto stock=document::PartDocument::load(src);
    kernel::OcctKernel engine;
    const Line lines[]={{{"","","s","a"},{0,0,0},{100,0,0}},{{"","","s","b"},{0,0,0},{0,100,0}},
                        {{"","","s","c"},{100,0,0},{100,100,0}}};
    {
        const Line beam{{"","","s","long"},{0,0,0},{6750.5,0,0}};
        const auto m=solve(prepare(std::array{beam}),{{"RHS",20.,10.}}).front();
        const auto item=make_member(engine,stock,src,directory/"custom-stock.prtz",m);
        const auto member=document::PartDocument::load(item.source_path);
        near(std::stod(member.user_parameters.at("L")),6750.5);
        check(document::catalogue_inputs(member.relations).empty(),"Frame length constrained by stock menu");
    }
    const auto tube_path=src.parent_path().parent_path().parent_path()/"08-TUBES/01-STRUCTURAL/CHS-EN10219-generated.prtz";
    for(const auto& [folder,code]:std::array{
            std::pair{"02-SEAMLESS","PT-EN10216-1"},std::pair{"03-WELDED","PT-EN10217-1"}}){
        const auto path=tube_path.parent_path().parent_path()/folder/(std::string(code)+"-generated.prtz");
        const auto stock_tube=document::PartDocument::load(path);
        const auto m=solve(prepare(std::span(lines,1)),{{std::string(code)+" 48.3x3.2",48.3,48.3}}).front();
        const auto item=make_member(engine,stock_tube,path,directory/(std::string(code)+".prtz"),m);
        near(item.calculated_source->volume,std::numbers::pi*3.2*(48.3-3.2)*100.);
    }
    const auto tube=document::PartDocument::load(tube_path);
    for(const double sweep:{std::numbers::pi/2.,1.4*std::numbers::pi}) {
        Line beam{{"","","arch","rail"},{1000.,0.,0.},{1000.*std::cos(sweep),1000.*std::sin(sweep),0.}};
        beam.arc={{},{0.,0.,1.},sweep};
        auto bent=solve(prepare(std::array{beam}),{{"CHS-EN10219 48.3x3.2",48.3,48.3}}).front();
        const auto arc=make_member(engine,tube,tube_path,directory/"bent-tube.prtz",bent);
        const auto stock_arc=document::PartDocument::load(arc.source_path);
        const auto& geo=arc.calculated_source->mesh.original_references;
        const auto ports=document::RelationProgram(stock_arc.relations).routing_ports();
        check(ports.size()==2,"Missing bent tube ports");
        for(const auto& port:ports){
            const auto frame=workspace::resolve_routing_port(port,geo);
            check(frame.has_value(),"Unresolved arc port");
            const auto sign=port.name=="A"?-1.:1.;
            near(frame->point.z,sign*1000.*std::sin(sweep*.5));
            near(frame->outward.z,sign*std::cos(sweep*.5));
        }
        const auto m=solve(prepare(std::array{beam}),{{"RHS",20.,10.}}).front();
        const auto item=make_member(engine,stock,src,directory/(sweep>3.?"major.prtz":"quarter.prtz"),m);
        std::vector<kernel::BodyResult> boundaries;
        auto native=document::PartDocument::load(item.source_path,&boundaries);
        native.relations="L = model.stock_length + 5\n";
        const auto values=workspace::part_relation_values(native,boundaries);
        near(values.at("model.stock_length"),1000.*sweep);
        workspace::apply_relation_parameters(native,values);
        near(std::stod(native.user_parameters.at("L")),std::round(1.e6*sweep)/1000.+5.);
    }
    const auto verify_length=[](document::PartDocument part,const auto& result,double expected) {
        part.relations="L = model.stock_length";
        const auto values=workspace::part_relation_values(part,result);
        check(values.contains("model.stock_length"),"Stock length missing after a cut");
        const auto actual=values.at("model.stock_length");
        if(std::abs(actual-expected)>1.e-5)throw std::runtime_error("Cut blank "+std::to_string(actual)+" vs "+std::to_string(expected));
    };
    {
        Line long_beam{{"","","roof","beam"},{500,0,0},{0,-500,0}};
        long_beam.arc={{},{0.,0.,1.},1.5*std::numbers::pi};
        auto m=solve(prepare(std::array{long_beam}),{{"RHS",20.,10.}}).front();
        m.arc_mitre={0.,0.};m.slope={.5,-.4};
        const auto item=make_member(engine,stock,src,directory/"long-mitres.prtz",m);
        std::vector<kernel::BodyResult> boundaries;
        auto native=document::PartDocument::load(item.source_path,&boundaries);
        verify_length(native,boundaries,m.blank_mm());
        check(!native.user_parameters.at("L").empty(),"Blank length lost on a long bend");
    }
    for(int test:{0,1,2,3,4,5,6,7}){
        const bool corner=test==0,brace=test==2||test==4;
        const double a=test==4?.52:test==3?1.12:std::numbers::pi/(brace?4.:2.);
        const Point start{},far{400.*std::cos(a),400.*std::sin(a),0};
        const bool reverse=test==3||test==4;
        std::vector<Line> axes{{{"","","s","bar"},reverse?far:start,reverse?start:far},
            {{"","","s","rail"},corner||brace?start:Point{-500,0,0},{500,0,0}}};
        if(test==6){
            axes[1].a=start;
            axes.push_back({{"","","s","rail2"},start,{-500,0,0}});
        }
        if(test==7)axes[1].a=start;
        if(brace)axes.push_back({{"","","s","rail2"},start,{0,500,0}});
        auto g=prepare(axes);
        if(test==7)for(auto& node:g.nodes)if(node.sources.size()==2)node.extended=1;
        const double gap=test==5?1.5:0.;
        for(auto& n:g.nodes)if(n.through)n.gap_mm=gap;
        const Settings base{{"CHS-EN10219 42.4x2.5",42.4,42.4},{},reverse};
        const auto initial=solve(g,base);
        const bool small=test>=3&&test<=5;
        const auto result=small?solve(g,base,{{initial[0].position,{{"CHS-EN10219 33.7x2.5",33.7,33.7},{},reverse}}}):initial;
        const auto& m=result[0];
        const int cuts=corner?0:brace?2:1;
        check(!m.manual&&m.saddles[reverse].size()==cuts,"Incorrect tube cutters");
        if(test==6)for(int j:{1,2})check(result[j].slope[0]==0.&&result[j].saddles[0].empty(),"Split rail was cut");
        const auto item=make_member(engine,tube,tube_path,directory/("tube-"+std::to_string(test)+".prtz"),m);
        std::vector<kernel::BodyResult> boundaries;
        auto native=document::PartDocument::load(item.source_path,&boundaries);
        check(native.history.size()==2+cuts&&native.family_table==document::serialize_family_table({}),"Tube history");
        for(int i=0;i<cuts;++i)check(native.history[2+i].combine_mode==document::CombineMode::Subtract&&
            native.sketches[2+i].circles.size()==1,"Missing editable tube cutter");
        const auto regenerated=engine.evaluate_history(native.kernel_operations());
        near(boundaries.back().volume,regenerated.back().volume);
        bool first=false,second=false,outside=false,inside=false;
        const double radius=small?16.85:21.2;
        for(const auto& v:regenerated.back().mesh.vertices){
            const auto across=reverse?v.x:v.y;
            const auto depth=reverse?v.y:v.x;
            const double r=std::hypot(across,depth);
            check(r<=radius+1.e-5&&r>=radius-2.5-1.e-5,"Wrong generated tube size");
            outside|=std::abs(r-radius)<1.e-5;
            inside|=std::abs(r-radius+2.5)<1.e-5;
            const auto run=200.+(reverse?-v.z:v.z);
            const auto x=run*std::cos(a)-(reverse?-across:across)*std::sin(a);
            const auto y=run*std::sin(a)+(reverse?-across:across)*std::cos(a);
            const double d=corner?y-x:std::hypot(y,depth)-21.2-gap;
            const double d2=std::hypot(x,depth)-21.2;
            check(d>=-1.e-5&&(!brace||d2>=-1.e-5),"Tube penetrates a support");
            first|=std::abs(d)<1.e-5;second|=std::abs(d2)<1.e-5;
        }
        check(outside&&inside,"Wrong tube wall");
        check(first&&(!brace||second),"Tube did not meet both supports");
    }

    std::cout<<"Tube families, mitre, butt, full and split tee, brace, gap and regeneration passed"<<std::endl;
    // A continuous round arch must leave the true toroidal saddle on
    // the post. Inspect the regenerated Part independently of the preview.
    const Settings chs{{"CHS-EN10219 42.4x2.5",42.4,42.4}};
    for(int test:{0,1,2,3}){
        const bool reverse=test%2;
        const double gap=test>=2?.75:0.;
        Line arch{{"","","roof","beam"},{500,0,0},{-500,0,0}};
        arch.arc={{},{0,0,1},std::numbers::pi};
        Line post{{"","","roof","post"},{test>=2?175.:0.,0,0},{0,500,0}};
        if(reverse)std::swap(post.a,post.b);
        const auto g=prepare(std::array{post,arch});
        auto s=chs;s.profile_gap_mm[!reverse]=gap;
        const auto m=solve(g,chs,{{solve(g,chs)[0].position,s}})[0];
        const auto item=make_member(engine,tube,tube_path,directory/("arch-tee-"+std::to_string(test)+".prtz"),m,
            [&](const std::string&)->const auto&{return tube;});
        const auto native=document::PartDocument::load(item.source_path);
        const auto result=engine.evaluate_history(native.kernel_operations());
        check(native.history.size()==3&&native.history.back().combine_mode==document::CombineMode::Subtract&&
            native.history.back().feature.sides[0].operation==document::FeatureSideOperation::Revolution&&
            result.back().calculation_errors.empty(),"Missing arched tube saddle");
        near(result.back().volume,item.calculated_source->volume);
        int touch=0;
        for(const auto& v:result.back().mesh.vertices){
            const auto x=m.midpoint.x+m.transverse.x*v.y+m.tangent.x*v.z;
            const auto y=m.midpoint.y+m.transverse.y*v.y+m.tangent.y*v.z;
            const double d=std::hypot(std::hypot(x,y)-500.,v.x)-21.2-gap;
            check(d>=-1.e-5,"Tube penetrates the torus");
            touch+=std::abs(d)<1.e-5;
        }
        check(touch>=6,"Missing contact with curved tube");
    }
    std::cout<<"Curved tube saddles passed"<<std::endl;
    for(int test:{0,1,2,3}){
        const bool reverse=test%2;
        const double gap=test>=2?1.5:0.;
        const double wa=21.2,wb=test>=2?16.85:wa;
        Line arch{{"","","roof","beam"},{500,0,0},{0,500,0},"a","b"};
        arch.arc={{},{0,0,1},std::numbers::pi/2};
        Line post{{"","","roof","post"},{500,0,0},{100,0,0},"a","c"};
        if(reverse){
            std::swap(arch.a,arch.b);std::swap(arch.first_point,arch.second_point);arch.arc.sweep*=-1.;
            std::swap(post.a,post.b);std::swap(post.first_point,post.second_point);
        }
        auto g=prepare(std::array{arch,post});
        Draft draft({});draft.defaults=chs;draft.restore(g);
        for(auto& n:g.nodes)if(n.corner_arc){n.set_arc_mitre(true);n.gap_mm=gap;}
        if(test>=2)draft.edits[solve(g,chs)[1].position]={{"CHS-EN10219 33.7x2.5",33.7,33.7}};
        const auto members=solve(g,chs,draft.edits);
        draft.remember(g);
        int errors=0;
        Draft reopened(draft.definition(g,members,errors));
        auto again=prepare(std::array{arch,post});reopened.restore(again);
        check(!errors&&solve(again,chs,reopened.edits)[0].arc_mitre==members[0].arc_mitre,"Lost arch corner");
        const auto left=std::sqrt((500.-wa)*(500.-wa)-wb*wb);
        const auto right=std::sqrt((500.+wa)*(500.+wa)-wb*wb);
        for(int i:{0,1}){
            const auto& m=members[i];
            const auto item=make_member(engine,tube,tube_path,directory/("arch-mitre-"+std::to_string(test)+"-"+std::to_string(i)+".prtz"),m);
            const auto native=document::PartDocument::load(item.source_path);
            const auto result=engine.evaluate_history(native.kernel_operations());
            if(!i)verify_length(native,result,m.blank_mm());
            check(native.history.size()==(i?2:3)&&result.back().calculation_errors.empty(),"Invalid arch mitre");
            near(result.back().volume,item.calculated_source->volume);
            int touch=0,far_end=0;
            for(const auto& v:result.back().mesh.vertices){
                const auto x=m.midpoint.x+m.transverse.x*v.y+m.tangent.x*v.z;
                const auto y=m.midpoint.y+m.transverse.y*v.y+m.tangent.y*v.z;
                // The remote end crosses the infinite plane a second time.
                // Its radial section must remain intact.
                if(!i&&x<250.){
                    far_end+=std::abs(x)<1.e-5&&std::abs(std::hypot(y-500.,v.x)-wa)<1.e-5;
                    continue;
                }
                const double d=(i?-1.:1.)*((x-left)*2.*wb+(y-wb)*(right-left))/std::hypot(2.*wb,right-left)-.5*gap;
                check(d>=-1.e-5,"Member crosses curved mitre");
                touch+=std::abs(d)<1.e-5;
            }
            check(touch>=6,"Face misses curved mitre");
            if(!i)check(far_end>=6,"Local mitre damaged remote end");
        }
    }
    for(double roll:{0.,17.,90.}){
        Line arch{{"","","roof","beam"},{500,0,0},{0,500,0}};
        arch.arc={{},{0,0,1},std::numbers::pi/2};
        const Line post{{"","","roof","post"},{500,0,0},{100,0,0}};
        auto g=prepare(std::array{post,arch});
        for(auto& n:g.nodes)if(n.corner_arc)n.set_arc_mitre(true);
        Settings rhs{{"RHS",20.,10.}};rhs.set_angle(roll);
        const auto m=solve(g,rhs)[1];
        const auto item=make_member(engine,stock,src,directory/("arch-box-"+std::to_string(int(roll))+".prtz"),m);
        const auto native=document::PartDocument::load(item.source_path);
        const auto result=engine.evaluate_history(native.kernel_operations());
        // The support of an RHS with 4 mm outer fillets is the support of
        // its inset rectangle plus the rolling circle, also at 17 degrees.
        const auto half=6.*std::abs(rhs.cosine())+std::abs(rhs.sine())+4.;
        const auto expected=m.reach_mm[1]+std::max(m.arc_reach(0,-half),m.arc_reach(0,half));
        verify_length(native,result,expected);
        near(std::stod(native.user_parameters.at("L")),std::round(expected*1000.)/1000.);
        check(result.size()==2&&result.back().volume<result.front().volume&&
            result.back().calculation_errors.empty(),"Rolled arch corner has no cut");
        near(result.back().volume,item.calculated_source->volume);
        int touch=0;
        for(const auto& v:result.back().mesh.vertices){
            const auto across=v.x*rhs.sine()+v.y*rhs.cosine();
            const auto x=m.midpoint.x+m.transverse.x*across+m.tangent.x*v.z;
            const auto y=m.midpoint.y+m.transverse.y*across+m.tangent.y*v.z;
            if(x<250.)continue;
            const auto d=y+*m.arc_mitre[0]+m.slope[0]*(500.-x);
            check(d>=-1.e-5,"Rolled arch crossed its cutting plane");
            touch+=std::abs(d)<1.e-5;
        }
        check(touch>=4,"Rolled arch misses its cutting plane");
    }
    std::cout<<"Curved tube and rolled RHS corners passed"<<std::endl;
    double baseline{};
    for(int i:{0,1,2,3}){
        auto g=prepare(std::span(lines,i==0?1:3));
        const double correction=i==3?-48.:0.;
        auto members=solve(g,{{"RHS",20.,10.},{correction,correction},i==2});
        const auto& m=members.front();
        auto item=make_member(engine,stock,src,directory/(std::to_string(i)+".prtz"),m);
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(item.source_path,&boundaries);
        verify_length(part,boundaries,m.blank_mm());
        check(part.document_id!=stock.document_id&&part.document_id==item.source_document_id,"Source identity reused");
        check(part.constructions.size()==(i?2:0),"Unexpected cut planes");
        if(i)for(int end:{0,1}){
            near(part.constructions[end].origin.z,end?50.:-50.);
            near(part.history.front().feature.sides[1-end].up_to.length_correction,correction);
        }
        const auto& r=boundaries.back();
        const double blank=std::array{100.,120.,110.,24.}[i];
        near(m.blank_mm(),blank);
        near(std::stod(part.user_parameters.at("L")),blank);
        double hi=-1000,lo=1000;
        for(auto p:r.mesh.vertices){lo=std::min(lo,p.z);hi=std::max(hi,p.z);}
        near(lo,-blank*.5);near(hi,blank*.5);
        if(!i) {
            baseline=r.volume;
            auto sample=part;
            sample.relations="BX = model.box_x\nBY = model.box_y\nBZ = model.box_z\nL = model.stock_length + 5\n";
            auto values=workspace::part_relation_values(sample,boundaries);
            near(values.at("model.box_x"),10.);
            near(values.at("model.box_y"),20.);
            near(values.at("model.box_z"),100.);
            auto no_mesh=boundaries;
            no_mesh.back().mesh={};
            near(workspace::part_relation_values(sample,no_mesh).at("model.stock_length"),100.);
            workspace::apply_relation_parameters(sample,values);
            auto units=sample.document_units;units["Length"]="cm";
            workspace::convert_relation_units(sample,units);sample.document_units=units;
            values=workspace::part_relation_values(sample,boundaries);
            near(values.at("model.box_z"),10.);
            workspace::apply_relation_parameters(sample,values);
            near(std::stod(sample.user_parameters.at("L")),10.5);
            check(!workspace::part_relation_values(sample,{}).contains("model.stock_length"),"Empty model supplied a length");
        }
        if(i<3)near(r.volume,baseline);
        else check(r.volume>0.&&r.volume<baseline*.24,"Incorrect short member");
        workspace::Workspace live;
        live.add_part(part,boundaries,item.source_path);
        workspace::PartCalculationPolicy policy;policy.refresh_physical_properties=true;policy.reject_errors=true;
        (void)workspace::regenerate_part(live,engine,part.document_id,policy);
        const auto& session=live.open_part(part.document_id)->session;
        near(session.calculated_boundaries().back().volume,r.volume);
        for(auto name:{"L","stock","mass"})check(session.document().user_parameters.at(name)==part.user_parameters.at(name),
            "Regeneration changed a member property");
        if(!i) {
            const auto id=part.document_id;
            auto& current=live.open_part(id)->session;
            auto program=current.document().relations;
            program.insert(program.find("model.stock_length")+std::string("model.stock_length").size()," + 5");
            program+="BX = model.box_x\nBZ = model.box_z\n";
            check(workspace::set_model_relations(live,id,program),"Stock correction not accepted");
            const auto revision=current.revision();
            check(!workspace::set_model_relations(live,id,program)&&current.revision()==revision,"Unchanged relation made an edit");
            check(current.undo()&&current.document().relations==part.relations,"Undo lost stock formula");
            check(current.redo()&&current.document().relations==program,"Redo lost stock correction");
            auto changed=current.document();
            changed.history[0].feature.sides[1].length+=12.;
            current.commit(changed,current.calculated_boundaries());
            (void)workspace::regenerate_part(live,engine,id,policy);
            const auto params=live.open_part(id)->session.document().user_parameters;
            near(std::stod(params.at("BX")),10.);
            near(std::stod(params.at("BZ")),112.);
            near(std::stod(params.at("L")),117.);
            auto job=workspace::prepare_document_save(live,id,item.source_path);
            const auto saved=job.write();
            check(workspace::complete_document_save(live,saved),"Cannot save corrected blank");
            const auto again=document::PartDocument::load(item.source_path);
            check(again.relations==program&&again.user_parameters.at("L")==params.at("L"),"Saved stock correction changed");
        }
    }
    // Two positions share one actual file. A later off-centre hole moves
    // with its copy while the site and the shared source are preserved.
    {
        const auto dir=directory/"shared";
        std::filesystem::create_directories(dir);
        const auto file=dir/"frame.asmz";
        auto graph=prepare(std::array{Line{{"","","s","a"},{},{200,0,0},"p","q"},
            Line{{"","","s","b"},{0,100,0},{200,100,0},"r","t"}});
        Draft draft({});draft.selected={"s"};draft.defaults.section={"RHS",20.,10.};
        draft.restore(graph);
        auto members=solve(graph,draft.defaults);
        draft.pairs[members[1].position]=members[0].position;
        draft.orientations[members[1].position]=1;
        draft.remember(graph);int errors=0;
        auto frame=draft.definition(graph,members,errors);frame.id="frame";
        auto doc=assembly::AssemblyDocument::create_default();
        workspace::Workspace live;
        Output out;
        const StockPaths paths{{"RHS",src}};
        prepare_members(live,file,engine,doc,frame,paths,members,out);out.committed=true;
        doc.save(file);
        const auto source=doc.components.front().source_path;
        check(source==dir/"frame-R01-Profile-01.prtz"&&out.created.size()==1,"Shared stock was not beside the Assembly");
        {
            Output collision;
            const auto occupied=source_stamp(source);
            const auto other=collision.next(file,1,1);
            check(other==dir/"frame-R01-Profile-01-02.prtz"&&source_stamp(source)==occupied,
                "Name collision overwrote existing stock");
            check(collision.next(file,2,1)==dir/"frame-R02-Profile-01.prtz","Frame number lost");
        }
        check(!std::filesystem::exists(dir/"frame-R01-Profile-01-02.prtz"),"Aborted frame left a file");
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(source,&boundaries);
        const auto id=part.document_id;
        live.add_part(part,boundaries,source);live.add_assembly(doc,file);live.activate(doc.document_id);
        auto rename=workspace::prepare_document_file_rename(live,id,"Příčka-01.prtz",dir);
        rename.stage();
        const auto receipt=rename.commit(live);
        check(receipt.ok()&&receipt.changed,"Cannot rename a shared frame member");
        auto rest=assembly::AssemblyDocument::load(file);
        const auto renamed=receipt.to;
        check(rest.components[0].source_path==renamed&&rest.components[1].source_path==renamed&&
            rest.frames[0].positions[1].source_stamp==source_stamp(renamed)&&
            rest.frames==live.open_assembly(doc.document_id)->session.document().frames,"Rename lost a frame source");
        frame=rest.frames.front();
        {
            auto changed=rest;
            auto edited=frame;
            auto longer=members;
            edited.positions[0].corrections[0]=2.;
            edited.positions[0].reach[0]+=2.;
            longer[0].reach_mm[0]+=2.;
            Output updated;
            prepare_members(live,file,engine,changed,edited,paths,longer,updated);
            const auto path=changed.components[0].source_path;
            check(path==renamed&&changed.components[1].source_path==path&&changed.components[0].source_document_id==id&&
                updated.created.empty()&&updated.updates.size()==1&&source_stamp(renamed)==frame.positions[0].source_stamp,
                "Rebuilding a renamed profile lost its identity or changed the saved file");
            auto edited_live=live;
            const auto owner=doc.document_id;
            updated.commit(edited_live,*edited_live.open_assembly(owner),changed);
            auto length=[&]{return std::stod(edited_live.open_part(id)->session.document().user_parameters.at("L"));};
            near(length(),202.);
            check(edited_live.open_part(id)->session.document().name=="Příčka-01"&&
                workspace::step_document_history(edited_live,owner,workspace::HistoryDirection::Undo),"Linked Part Undo failed");
            near(length(),200.);
            check(workspace::step_document_history(edited_live,id,workspace::HistoryDirection::Redo),"Linked Part Redo failed");
            near(length(),202.);
            check(source_stamp(renamed)==frame.positions[0].source_stamp,"Unsaved edit overwrote source");
            auto save_linked=[&](double expected){
                auto job=workspace::prepare_document_save(edited_live,owner,file);
                check(workspace::complete_document_save(edited_live,job.write()),"Linked save failed");
                auto reopened=assembly::AssemblyDocument::load(file);
                const auto disk=document::PartDocument::load(renamed);
                near(std::stod(disk.user_parameters.at("L")),expected);
                check(disk.document_id==id&&disk.name=="Příčka-01"&&
                    reopened.frames==edited_live.open_assembly(owner)->session.document().frames,
                    "Linked save changed identity or left stale frame stamps");
                for(const auto& p:reopened.frames.front().positions){
                    const auto* c=reopened.find_occurrence(p.occurrence);
                    check(c&&c->source_path==renamed&&c->source_document_id==id&&p.source_stamp==source_stamp(renamed),
                        "Part checkpoint differed between shared positions");
                }
            };
            save_linked(202.);
            check(workspace::step_document_history(edited_live,owner,workspace::HistoryDirection::Undo),"Post-save Undo failed");
            near(length(),200.);
            save_linked(200.);
            check(workspace::step_document_history(edited_live,owner,workspace::HistoryDirection::Redo),"Post-save Redo failed");
            near(length(),202.);
            check(workspace::step_document_history(edited_live,owner,workspace::HistoryDirection::Undo),"Cannot restore original length");
            live=std::move(edited_live);
            rest=assembly::AssemblyDocument::load(file);
            frame=rest.frames.front();
        }
        frame.positions[1].height_offset_mm=1.;
        members[1].midpoint.z=1.;
        prepare_members(live,file,engine,rest,frame,paths,members,out);
        check(rest.components[1].source_path==renamed,"Placement after rename lost the shared source");
        part=document::PartDocument::load(renamed);
        auto hole=sketcher::Sketch::create_default();
        auto cut=document::PartDocument::create_feature_container(hole.id);
        hole.owner_container_id=cut.id;cut.combine_mode=document::CombineMode::Subtract;
        cut.placement.z=55.;
        cut.placement.rotation_y=cut.placement.absolute_rotation_y=cut.placement.rotation_offset_y=90.;
        (void)hole.add_circle(0.,3.,1.);
        for(auto& side:cut.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=10.;}
        part.history.push_back(cut);part.sketches.push_back(hole);
        part.insert_history_entry(document::PartHistoryKind::Feature,cut.id);
        part.resolve_constructions();
        part.synchronize_dimension_identifiers();
        auto result=engine.evaluate_history(part.kernel_operations());
        check(result.size()==2&&result.back().calculation_errors.empty(),"Missing hole");
        near(result.front().volume-result.back().volume,4.*std::numbers::pi);
        part.save(renamed,result);
        const auto drilled=source_stamp(renamed);
        for(auto& component:rest.components)component.calculated_source=result.back();
        for(int code:{2,3,4,1}){
            frame.positions[1].copy_orientation=code;
            prepare_members(live,file,engine,rest,frame,paths,members,out);
            check(rest.components[1].source_path==renamed&&source_stamp(renamed)==drilled,"Flip wrote the drilled Part");
            auto scene=rest.build_scene();
            const auto fit=Match::from_orientation(code);
            bool original=false,copy=false;
            for(const auto& p:scene.vertices){
                original|=std::abs(std::hypot(p.x-155.,p.y-3.)-1.)<1.e-5;
                copy|=std::abs(std::hypot(p.x-(fit.reverse_ends?45.:155.),p.y-(fit.reverse_width?97.:103.))-1.)<1.e-5;
            }
            check(original&&copy,"Hole appeared at the wrong end or side");
        }
        frame.positions[1].master.clear();
        frame.positions[1].copy_orientation=0;
        Output detached;
        prepare_members(live,file,engine,rest,frame,paths,members,detached);
        check(rest.components[0].source_path==renamed&&source_stamp(renamed)==drilled&&
            rest.components[1].source_path!=renamed&&rest.frames.front().positions[1].master.empty(),
            "Detaching after drilling lost the original or kept the hole");
        near(rest.components[1].calculated_source->volume,result.front().volume);
    }
    // A single mitre forces end-for-end reuse when the opposite post was drawn downwards.
    for(bool turn:{false,true}){
        auto reversed=lines[2];
        std::swap(reversed.a,reversed.b);
        auto g=prepare(std::array{lines[0],lines[1],reversed});
        for(auto& n:g.nodes)if(n.kind==Joint::Mitre)n.gap_mm=2.;
        const auto m=solve(g,{{"RHS",20.,10.},{},turn});
        const auto fit=match(m[1],m[2]);
        check(find_matches(m)[2]==1&&fit&&fit->reverse_ends,"Opposite post did not reverse its ends");
        auto post=make_member(engine,stock,src,directory/(turn?"reversed-90.prtz":"reversed-0.prtz"),m[1]);
        auto frame=assembly::AssemblyDocument::create_default();
        post.placement=member_placement(m[1],m[2],*fit);
        frame.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,post.occurrence_id);
        frame.components.push_back(std::move(post));
        const auto scene=frame.build_scene();
        const double half=turn?5.:10.;
        bool inner=false,outer=false,top=false;
        for(const auto& v:scene.vertices){
            const auto across=v.x-100.;
            const auto gap=(across+v.y)/std::sqrt(2.);
            check(std::abs(across)<=half+1.e-5&&std::abs(v.z)<=15.-half+1.e-5&&
                gap>=1.-1.e-5&&v.y<=100.+1.e-5,"Reused post crossed a stock or cut boundary");
            if(std::abs(gap-1.)<1.e-5){
                inner|=std::abs(across+half)<1.e-5;
                outer|=std::abs(across-half)<1.e-5;
            }
            top|=std::abs(v.y-100.)<1.e-5;
        }
        check(inner&&outer&&top,"Reversed post missed the mitre or free end");
    }
    for(bool mitre:{false,true}){
        auto g=prepare(std::span(lines,mitre?3:1));
        if(mitre)g.nodes.at(g.stations[0].front()).gap_mm=2.;
        const auto m=solve(g,{{"RHS",20.,10.},{0.,3.},false}).front();
        const auto path=directory/(mitre?"gap.prtz":"post.prtz");
        auto item=make_member(engine,stock,src,path,m);
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(item.source_path,&boundaries);
        auto& sides=part.history.front().feature.sides;
        near(part.constructions.at(0).origin.z,-50.);near(part.constructions.at(1).origin.z,50.);
        near(sides[1].up_to.length_correction,mitre?-std::sqrt(2.):0.);
        near(sides[0].up_to.length_correction,3.);
        const auto high=[](const auto& r){double z=-1000.;for(auto p:r.mesh.vertices)z=std::max(z,p.z);return z;};
        near(high(boundaries.back()),mitre?63.:53.);
        for(double delta:{-2.,1.}){
            sides[0].up_to.length_correction=delta;
            const auto result=engine.evaluate_history(part.kernel_operations());
            near(high(result.back()),(mitre?60.:50.)+delta);
            near(part.constructions[1].origin.z,50.);
        }
    }
    for(int end:{0,1}){
        const Point corner{},far{200,200,0};
        auto g=prepare(std::array{lines[0],lines[1],Line{{"","","s","d"},end?far:corner,end?corner:far}});
        auto& n=g.nodes[g.stations[0].front()];
        check(n.brace==2,"Missing internal brace");
        n.brace_gap_mm=.75;
        auto members=solve(g,{{"RHS",20.,10.},{},bool(end)});
        const auto& m=members.at(2);
        check(m.second_cut[end].has_value()&&!m.manual,"Missing second brace plane");
        const auto path=directory/(std::string("pointed-")+std::to_string(end)+".prtz");
        auto item=make_member(engine,stock,src,path,m);
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(item.source_path,&boundaries);
        check(part.constructions.size()==3&&part.history.front().feature.sides[1-end].targets.size()==2,
            "Pointed member lost a plane");
        const auto verify_tip=[&](const auto& result){
            const auto reach=std::sqrt(2.)*(100.-(end?5.:10.)-.75);
            bool plus=false,minus=false,apex=false;
            for(auto p:result.mesh.vertices){
                const double across=end?p.x:p.y;
                const double z=end?p.z:-p.z;
                check(z+std::abs(across)<=reach+1.e-5,"Brace penetrates the corner");
                if(std::abs(z+std::abs(across)-reach)<1.e-5){
                    plus|=across>1.;minus|=across< -1.;apex|=std::abs(across)<1.e-5;
                }
            }
            check(plus&&minus&&apex&&result.volume>0.,"Missing pointed profile faces");
        };
        verify_tip(boundaries.back());
        auto result=engine.evaluate_history(part.kernel_operations());
        verify_tip(result.back());near(boundaries.back().volume,result.back().volume);
    }
    // Check an oblique casing and unequal-angle interior junction against
    // the two independent half-spaces after native save and regeneration.
    int test=0;
    for(double tilt:{0.,15.,30.})for(double angle:{.96,2.1,0.}){
        if(tilt!=0.&&angle!=2.1)continue;
        const auto ray=[](double a){return Point{300*std::cos(a),300*std::sin(a),0};};
        const double axis=angle*.5+tilt*std::numbers::pi/180.;
        auto g=prepare(std::array{Line{{"","","s","tip"},{},ray(axis)},
            Line{{"","","s","a"},{},ray(angle?0.:2.1)},Line{{"","","s","b"},{},ray(angle?angle:4.)}});
        auto& n=g.nodes[g.stations[0].front()];
        if(angle)n.brace_gap_mm=.5;else n.gap_mm=1.;
        auto result=solve(g,{{"RHS",20.,10.}});
        const auto& m=result.front();
        check(bool(m.second_cut[0]),"Missing oblique planes");
        const auto path=directory/(std::string("oblique-")+std::to_string(++test)+".prtz");
        auto item=make_member(engine,stock,src,path,m);
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(item.source_path,&boundaries);
        auto regenerated=engine.evaluate_history(part.kernel_operations());
        near(regenerated.back().volume,boundaries.back().volume);
        check(part.relations.find("L = model.stock_length")!=std::string::npos,"Missing blank relation");
        const auto measured=workspace::part_relation_values(part,boundaries).at("model.stock_length");
        near(std::stod(part.user_parameters.at("L")),std::round(measured*1000.)/1000.);
        check(measured<=m.blank_mm()+1.e-5&&measured>m.blank_mm()-8.,"Unexpected oblique cut length");
        for(double other:{angle?0.:2.1,angle?angle:4.}){
            int touching=0;
            for(auto p:regenerated.back().mesh.vertices){
                const double x=(150.+p.z)*std::cos(axis)-p.y*std::sin(axis);
                const double y=(150.+p.z)*std::sin(axis)+p.y*std::cos(axis);
                const double d=angle?(other==0.?y:x*std::sin(other)-y*std::cos(other))-10.:
                    ((1.-std::cos(other))*x-std::sin(other)*y)/std::hypot(1.-std::cos(other),std::sin(other));
                check(d>=.5-1.e-5,"Regenerated cut crossed adjacent profile");
                if(std::abs(d-.5)<1.e-5)++touching;
            }
            check(touching>=3,"Regenerated member lost an end patch");
        }
    }
    // A shared V tip and an arch on the opposite end of the same rolled Part.
    for(double roll:{0.,15.,30.,90.})for(bool reverse:{false,true}){
        Line rail{{"","","roof","foot"},{-480,0,0},{480,0,0}};
        Line left{{"","","roof","left"},{},{-140,480,0}},right{{"","","roof","right"},{},{140,480,0}};
        Line arc{{"","","roof","arch"},{500,0,0},{-500,0,0}};
        arc.arc={{},{0,0,1},std::numbers::pi};
        if(reverse)std::swap(left.a,left.b);
        const auto graph=prepare(std::array{rail,left,right,arc});
        Settings angled{{"RHS",20.,10.}};angled.set_angle(roll);
        const auto members=solve(graph,angled);
        const auto& m=members[1];
        check(!m.manual&&m.second_cut[reverse]&&m.circular_cut[!reverse],"Missing V and arch trims");
        auto item=make_member(engine,stock,src,directory/("vee-"+std::to_string(++test)+".prtz"),m);
        auto part=document::PartDocument::load(item.source_path);
        auto result=engine.evaluate_history(part.kernel_operations());
        bool bottom=false,tip=false,roof=false;
        for(auto p:result.back().mesh.vertices){
            const auto v=p.x*angled.sine()+p.y*angled.cosine();
            const auto q=kernel::dimension_add(m.midpoint,kernel::dimension_add(
                kernel::dimension_scale(m.tangent,p.z),kernel::dimension_scale(m.transverse,v)));
            const auto r=std::hypot(q.x,q.y);
            check(q.x<=1.e-5&&q.y>=angled.width()*.5-1.e-5&&r<=500.-angled.width()*.5+1.e-5,
                "Rolled V crossed a supporting plane or arch");
            tip|=std::abs(q.x)<1.e-5;bottom|=std::abs(q.y-angled.width()*.5)<1.e-5;
            roof|=std::abs(r-500.+angled.width()*.5)<1.e-5;
        }
        check(bottom&&tip&&roof,"V lost a cap");
    }
    // At a V the shared clearance shifts the divider, but the rail cutter
    // must keep its own axis. Verify both interfaces in assembly coordinates.
    for(bool reverse:{false,true}){
        Line rail{{"","","s","rail"},{-300,0,0},{300,0,0}};
        Line left{{"","","s","left"},{},{-140,480,0}},right{{"","","s","right"},{},{140,480,0}};
        if(reverse)std::swap(left.a,left.b);
        auto g=prepare(std::array{rail,left,right});
        Settings base{{"RHS",20.,10.}},branch=base;
        base.set_angle(45.);
        const auto initial=solve(g,base);
        const auto pos=initial[1].position;
        g.nodes[reverse?pos.last:pos.first].gap_mm=.8;
        branch.profile_gap_mm[reverse]=.8;
        // Equal projected branch widths put the unshifted divider at x = 0.
        auto other=branch;
        other.profile_gap_mm={.8,std::nullopt};
        const auto m=solve(g,base,{{pos,branch},{initial[2].position,other}})[1];
        check(m.copes[reverse].size()==1&&m.second_cut[reverse]&&!m.manual,"Missing V rail cutter");
        auto item=make_member(engine,stock,src,directory/("vee-cope-"+std::to_string(++test)+".prtz"),m,
            [&](const std::string&)->const auto&{return stock;});
        const auto part=document::PartDocument::load(item.source_path);
        const auto result=engine.evaluate_history(part.kernel_operations());
        check(result.size()==2&&result.back().volume>0.&&result.back().calculation_errors.empty(),"Invalid V cope");
        bool divider=false,contact=false;
        for(const auto& v:result.back().mesh.vertices){
            const auto x=m.midpoint.x+m.tangent.x*v.z+m.transverse.x*v.y;
            const auto y=m.midpoint.y+m.tangent.y*v.z+m.transverse.y*v.y;
            const auto d=std::max(std::abs(y+v.x)/std::sqrt(2.)-5.,std::abs(y-v.x)/std::sqrt(2.)-10.);
            check(d>=.8-1.e-5&&x<=-.4+1.e-5,"V crossed the rail or divider");
            divider|=std::abs(x+.4)<1.e-5;
            contact|=std::abs(d-.8)<1.e-5;
        }
        check(divider,"V lost the shared divider after coping");
        check(contact,"V lost contact with the rolled rail after coping");
    }
    // Real section over a straight rail. Both tilted faces cut the post.
    for(double roll:{-30.,15.,45.})for(bool reverse:{false,true}){
        Line rail{{"","","t","rail"},{-300,0,0},{300,0,0}};
        Line leg{{"","","t","leg"},{},{50,240,0}};
        if(reverse)std::swap(leg.a,leg.b);
        const auto layout=prepare(std::array{rail,leg});
        Settings s{{"RHS",20.,10.}};s.set_angle(roll);
        Settings branch{s.section};branch.set_angle(21.);branch.profile_gap_mm[reverse]=.8;
        auto pair=solve(layout,s,{{solve(layout,s)[1].position,branch}});
        const auto& m=pair[1];
        auto item=make_member(engine,stock,src,directory/("cope-"+std::to_string(++test)+".prtz"),m,
            [&](const std::string&)->const auto&{return stock;});
        const auto part=document::PartDocument::load(item.source_path);
        auto result=engine.evaluate_history(part.kernel_operations());
        check(result.size()==2&&result.back().volume>0.&&result.back().volume<result.front().volume,"Missing section cope");
        int contact=0;
        for(auto p:result.back().mesh.vertices){
            const auto w=p.x*branch.sine()+p.y*branch.cosine();
            const auto y=m.midpoint.y+m.tangent.y*p.z+m.transverse.y*w;
            const auto z=p.y*branch.sine()-p.x*branch.cosine();
            const double d=std::max(std::abs(s.sine()*y-s.cosine()*z)-5.,std::abs(s.cosine()*y+s.sine()*z)-10.);
            check(d>=.8-1.e-5,"Section cope violated the weld gap");
            if(std::abs(d-.8)<1.e-5)++contact;
        }
        check(contact>=3,"Section cope lost face contact");
    }
    // Either member can continue through the corner. Check the actual cut
    // after reload against the independently rotated faces of the support.
    for(double roll:{45.,101.,-30.})for(bool reverse:{false,true})for(int support:{0,1}){
        Line base{{"","","s","base"},{},{500,0,0}},post{{"","","s","post"},{},{0,500,0}};
        if(reverse){std::swap(base.a,base.b);std::swap(post.a,post.b);}
        auto g=prepare(std::array{base,post});
        for(auto& n:g.nodes)if(can_extend(g,n))n.extended=support;
        Settings rail{{"RHS",20.,10.}},branch=rail;
        rail.set_angle(roll);
        const double gap=reverse?.35:0.;
        branch.profile_gap_mm[reverse]=gap;
        const auto initial=solve(g,rail);
        const auto pair=solve(g,rail,{{initial[1-support].position,branch}});
        const auto& m=pair[1-support];
        const auto& through=pair[support];
        check(!m.manual&&m.copes[reverse].size()==1&&through.copes[reverse].empty()&&
            std::abs(through.reach_mm[reverse]-260.)<1.e-6,"Incorrect butt corner roles");
        auto item=make_member(engine,stock,src,directory/("butt-cope-"+std::to_string(++test)+".prtz"),m,
            [&](const std::string&)->const auto&{return stock;});
        const auto part=document::PartDocument::load(item.source_path);
        const auto result=engine.evaluate_history(part.kernel_operations());
        check(result.size()==2&&result.back().volume>0.&&result.back().calculation_errors.empty(),"Invalid butt cope");
        int contact=0;
        for(const auto& v:result.back().mesh.vertices){
            const auto x=m.midpoint.x+m.tangent.x*v.z+m.transverse.x*v.y;
            const auto y=m.midpoint.y+m.tangent.y*v.z+m.transverse.y*v.y;
            const auto u=x*through.transverse.x+y*through.transverse.y;
            const auto d=std::max(std::abs(u*rail.sine()+v.x*rail.cosine())-5.,
                                  std::abs(u*rail.cosine()-v.x*rail.sine())-10.);
            check(d>=gap-1.e-5,"Butt cope crosses the support");
            if(std::abs(d-gap)<1.e-5)++contact;
        }
        check(contact>=3,"Butt cope lost contact with the rolled face");
    }
    // Both rails trim the same brace. Test the actual Part in the assembly
    // frame against the two independent, rotated rectangles after reload.
    for(double roll:{45.,101.,-30.})for(bool reverse:{false,true}){
        Line base{{"","","s","base"},{},{500,0,0}},post{{"","","s","post"},{},{0,500,0}};
        Line leg{{"","","s","leg"},{},{300,240,0}};
        leg.sketch_normal={0,0,1};
        if(reverse){std::swap(leg.a,leg.b);std::swap(base.a,base.b);}
        const auto g=prepare(std::array{base,post,leg});
        Settings rail{{"RHS",20.,10.}},upright=rail,brace=rail;
        rail.set_angle(roll);upright.set_angle(90.);
        const double gap=reverse?.35:0.;
        brace.profile_gap_mm[reverse]=gap;
        brace.height_offset_mm=reverse?1.:0.;
        const auto initial=solve(g,rail);
        auto m=solve(g,rail,{{initial[1].position,upright},{initial[2].position,brace}})[2];
        check(m.copes[reverse].size()==2&&m.second_cut[reverse]&&!m.manual,"Missing paired brace cutters");
        auto item=make_member(engine,stock,src,directory/("brace-cope-"+std::to_string(++test)+".prtz"),m,
            [&](const std::string&)->const auto&{return stock;});
        const auto part=document::PartDocument::load(item.source_path);
        const auto result=engine.evaluate_history(part.kernel_operations());
        check(result.size()==3&&result.back().volume>0.&&result.back().calculation_errors.empty(),"Invalid brace cope");
        bool base_contact=false,post_contact=false;
        for(const auto& v:result.back().mesh.vertices){
            const auto x=m.midpoint.x+m.tangent.x*v.z+m.transverse.x*v.y;
            const auto y=m.midpoint.y+m.tangent.y*v.z+m.transverse.y*v.y;
            const auto z=m.midpoint.z-v.x;
            const auto u=reverse?-y:y;
            const auto a=std::max(std::abs(u*rail.sine()-z*rail.cosine())-5.,
                                  std::abs(u*rail.cosine()+z*rail.sine())-10.);
            check(a>=gap-1.e-5&&x>=5.+gap-1.e-5,"Brace interferes with rolled rail or post");
            base_contact|=std::abs(a-gap)<1.e-5;
            post_contact|=std::abs(x-5.-gap)<1.e-5;
            const auto limit=m.rim_reach(reverse,v.y,-v.x);
            check((reverse?v.z:-v.z)<=limit+1.e-5,"Brace projects behind the visible rail face");
        }
        check(base_contact&&post_contact,"Brace misses one of its two supports");
    }
    // A continuous roof, with intermediate and terminal posts. Check the
    // calculated Part after a native reload, including both local Sketch planes.
    for(double tilt:{-30.,-15.,15.,30.})for(const bool turn:{false,true})for(const bool reverse:{false,true}){
        Line arc{{"","","roof","beam"},{500,0,0},{-500,0,0}};
        arc.arc={{},{0,0,1},std::numbers::pi};
        const auto angle=tilt*std::numbers::pi/180.;
        Line post{{"","","roof","post"},{140-300*std::sin(angle),480-300*std::cos(angle),0},{140,480,0}};
        if(reverse)std::swap(post.a,post.b);
        auto plan=prepare(std::array{post,arc});
        for(auto& n:plan.nodes)if(n.through)n.gap_mm=1.5;
        auto members=solve(plan,{{"RHS",20.,10.},{},turn});
        const auto& m=members[0];
        check(!m.manual&&m.circular_cut[reverse?0:1]&&!members[1].manual,"Arch not joined");
        const auto output=directory/("post-"+std::to_string(++test)+".prtz");
        auto item=make_member(engine,stock,src,output,m);
        const auto part=document::PartDocument::load(output);
        check(part.history.size()==2&&part.history.back().combine_mode==document::CombineMode::Subtract,
            "Missing native arc trim");
        const auto regenerated=engine.evaluate_history(part.kernel_operations());
        check(regenerated.size()==2&&regenerated.back().volume>0.&&regenerated.front().volume>regenerated.back().volume,
            "Arc subtraction did not remove material");
        int contacts=0;
        for(const auto& v:regenerated.back().mesh.vertices){
            const auto y=turn?v.x:v.y;
            const auto px=m.midpoint.x+m.tangent.x*v.z+m.transverse.x*y;
            const auto py=m.midpoint.y+m.tangent.y*v.z+m.transverse.y*y;
            const double d=500.-(turn?5.:10.)-1.5-std::hypot(px,py);
            check(d>=-1.e-5,"Post protrudes through the arch");
            if(std::abs(d)<1.e-5)++contacts;
        }
        check(contacts>=4,"Post did not touch the exact circular envelope");
    }
    for(double tilt:{15.,30.}){
        // A narrow diagonal may miss the bisector of the two rails entirely.
        const double a=std::numbers::pi*(45.-tilt)/180.;
        auto joint=prepare(std::array{Line{{"","","s","tip"},{},{400*std::cos(a),400*std::sin(a),0}},
            Line{{"","","s","a"},{},{400,0,0}},Line{{"","","s","b"},{},{0,400,0}}});
        auto p=solve(joint,{{"SHS",80.,80.}});
        auto narrow=solve(joint,{{"SHS",80.,80.}},{{p[0].position,{{"RHS",20.,10.}}}});
        check(!narrow[0].manual&&!narrow[0].second_cut[0],"Impossible point did not become a single cut");
        for(const auto pt:narrow[0].outline)check(pt.y>=40.-1.e-6&&pt.x>=40.-1.e-6,"Single cut penetrated a rail");
    }
    struct Shape {const char* path;Section section;};
    const Shape shapes[]={
        {"11-I-SECTIONS/01-IPN/IPN-EN10365-080-L200.prtz",{"IPN 80",80,42}},
        {"11-I-SECTIONS/02-IPE/IPE-EN10365-080-L200.prtz",{"IPE 80",80,46}},
        {"11-I-SECTIONS/03-HEA/HEA-EN10365-100-L200.prtz",{"HEA 100",96,100}},
        {"11-I-SECTIONS/04-HEB/HEB-EN10365-100-L200.prtz",{"HEB 100",100,100}},
        {"11-I-SECTIONS/05-HEM/HEM-EN10365-140-L200.prtz",{"HEM 140",160,146}},
        {"12-U-SECTIONS/01-UPN/UPN-EN10365-030-L200.prtz",{"UPN 30",30,33}},
        {"12-U-SECTIONS/02-UPE/UPE-EN10365-080-L200.prtz",{"UPE 80",80,50}},
        {"09-ANGLES/01-EQUAL-L/EA-EN10056-1-020x020x003-L200.prtz",{"EA 20×20×3",20,20}},
        {"09-ANGLES/02-UNEQUAL-L/UA-EN10056-1-030x020x003-L200.prtz",{"UA 30×20×3",30,20}},
        {"15-TEE/T-EN10055-020-L200.prtz",{"T 20",20,20}}
    };
    for(const auto& [relative,section]:shapes){
        const auto file=src.parent_path().parent_path().parent_path()/relative;
        auto native=document::PartDocument::load(file);
        std::cout<<"Testing "<<section.stock<<std::endl;
        {
            // Cope the RHS with the actual open section of a rolled rail.
            auto plan=prepare(std::array{Line{{"","","s","rail"},{-300,0,0},{300,0,0}},
                Line{{"","","s","post"},{},{0,300,0}}});
            Settings rail{section};
            // Present the flange of L and T stock towards the rising post.
            rail.set_angle(section_center(section).y>0.?-165.:15.);
            Settings leg{{"RHS",20.,10.}};leg.profile_gap_mm[0]=.5;
            const auto beam=solve(plan,rail,{{solve(plan,rail)[1].position,leg}}).at(1);
            auto item=make_member(engine,stock,src,directory/("rolled-cope-"+std::to_string(++test)+".prtz"),beam,
                [&](const std::string&)->const auto&{return native;});
            const auto reloaded=document::PartDocument::load(item.source_path);
            const auto bodies=engine.evaluate_history(reloaded.kernel_operations());
            check(bodies.size()==2&&bodies.back().volume>0.&&bodies.back().volume<bodies.front().volume&&
                bodies.back().calculation_errors.empty(),"Open section cutter failed");
        }
        for(bool turn:{false,true}){
            const auto planned=solve(prepare(std::array{Line{{"","","s","bar"},{},{500,0,0}},
                Line{{"","","s","cap"},{},{0,500,0}}}),{section,{},turn});
            const auto& beam=planned[0];
            const auto part=make_member(engine,native,file,directory/("rolled-"+std::to_string(++test)+".prtz"),beam);
            std::vector<kernel::BodyResult> boundaries;
            const auto loaded=document::PartDocument::load(part.source_path,&boundaries);
            check(boundaries.back().volume>0.,"Missing rolled section solid");
            auto placement=member_placement(beam,beam,{});
            const auto center=section_center(section);
            near(placement.x,250.);
            near(placement.y,turn?-center.x:-center.y);
            near(placement.z,turn?-center.y:center.x);
            for(const auto& v:boundaries.back().mesh.vertices){
                const auto y=turn?v.x-center.x:v.y-center.y;
                check(v.z+250.>=y-1.e-5,"Rolled section crossed its cutting plane");
            }
        }
    }
    check(!stamp.empty()&&stamp==source_stamp(src),"Modified original stock");
    std::cout<<"RHS editable cuts, short brace, blank, mass and regeneration passed"<<std::endl;
}
