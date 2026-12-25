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
    check(!stamp.empty()&&stamp==source_stamp(src),"Modified original stock");
    std::cout<<"RHS editable cuts, short brace, blank, mass and regeneration passed"<<std::endl;
}
