void member_parts(const std::filesystem::path& directory){
    using namespace workspace::frame;
    const auto src=std::filesystem::path("config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/16-HOLLOW-SECTIONS")/
        "02-RHS/RHS-EN10219-2-020x010x002-L200.prtz";
    const auto stamp=source_stamp(src);
    const auto stock=document::PartDocument::load(src);
    kernel::OcctKernel engine;
    const Line lines[]={{{"","","s","a"},{0,0,0},{100,0,0}},{{"","","s","b"},{0,0,0},{0,100,0}},
                        {{"","","s","c"},{100,0,0},{100,100,0}}};
    double baseline{};
    for(int i:{0,1,2,3}){
        auto g=prepare(std::span(lines,i==0?1:3));
        const double correction=i==3?-48.:0.;
        auto members=solve(g,{{"RHS",20.,10.},{correction,correction},i==2});
        const auto& m=members.front();
        auto item=make_member(engine,stock,src,directory/(std::to_string(i)+".prtz"),m);
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(item.source_path,&boundaries);
        check(part.document_id!=stock.document_id&&part.document_id==item.source_document_id,"Source identity reused");
        check(part.constructions.size()==(i?2:0),"Unexpected cut planes");
        const auto& r=boundaries.back();
        const double blank=std::array{100.,120.,110.,24.}[i];
        near(m.blank_mm(),blank);
        near(std::stod(part.user_parameters.at("L")),blank);
        double hi=-1000,lo=1000;
        for(auto p:r.mesh.vertices){lo=std::min(lo,p.z);hi=std::max(hi,p.z);}
        near(lo,-blank*.5);near(hi,blank*.5);
        if(!i)baseline=r.volume;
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
    for(double angle:{.96,2.1,0.}){
        const auto ray=[](double a){return Point{300*std::cos(a),300*std::sin(a),0};};
        const double axis=angle*.5;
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
        // The relation preserves the nominal length. This factory Part
        // displays parameter values rounded to three decimal places.
        auto length=part.relations.find("L = ");
        check(length!=std::string::npos,"Missing blank length");
        near(std::stod(part.relations.substr(length+4)),m.blank_mm());
        near(std::stod(part.user_parameters.at("L")),std::round(m.blank_mm()*1000.)/1000.);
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
    check(!stamp.empty()&&stamp==source_stamp(src),"Modified original stock");
    std::cout<<"RHS editable cuts, short brace, blank, mass and regeneration passed"<<std::endl;
}
