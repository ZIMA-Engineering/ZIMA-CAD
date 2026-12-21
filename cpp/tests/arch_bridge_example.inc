// Replay two independent force histories on the fixed 12 m bridge. The
// distributed example applies 50 kN per side. The eccentric example applies
// 100 kN on the negative-Z side. Combine signed responses before taking peaks.
void check_bridge_history(const Mesh& mesh,const Definition& supports,
                          const FrameResult& distributed,const FrameResult& eccentric){
    using namespace zima::analysis;
    const auto left=LoadHistory::create(LoadAxis::Seconds,LoadQuantity::ForceN,
        {{0,0},{1,50000},{2,100000},{3,0},{4,0},{5,-25000},{6,0}},true);
    const auto right=LoadHistory::create(LoadAxis::Seconds,LoadQuantity::ForceN,
        {{0,0},{1,50000},{2,0},{3,100000},{4,0},{5,-25000},{6,0}},true);
    check(left&&right,"Bridge histories rejected");
    check(left->evaluate(7.5)==75000.&&right->evaluate(7.5)==25000.,"Bridge cycle phase or interpolation");
    using namespace app::wire_results;
    const auto groups=ForceGroups::make(mesh,supports,2);
    check(groups&&groups->totals==std::array<double,2>{50000.,50000.}&&
          !ForceGroups::make(mesh,supports,1),"Bridge group split");
    LoadResponses responses(mesh,supports,*groups);
    double worst_mm=0,worst_N=0;
    for(const double t:{0.,.5,1.,1.5,2.,2.25,2.5,3.,3.5,4.,5.,6.,7.5}){
        const double a=left->evaluate(t).value(),b=right->evaluate(t).value();
        const double u=b/50000.,v=(a-b)/100000.;
        // Independently rebuild the nodal loads from the two deck sides.
        auto direct=supports;
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            const auto p=mesh.nodes[i];
            const bool deck=p.x>1&&p.x<11999&&std::abs(p.y)<1;
            direct.joints[i].force_N={0.,deck?-(p.z<0?a:b)/5.:0.,0.};
        }
        const auto result=solve_frame(mesh,direct);
        const auto& replay=responses.evaluate(a,b);
        const auto same=[](const auto& self,const auto& observed,const auto& expected,double tolerance)->bool {
            if constexpr(std::is_arithmetic_v<std::decay_t<decltype(observed)>>)return std::abs(observed-expected)<tolerance;
            else{
                if(observed.size()!=expected.size())return false;
                for(std::size_t i=0;i<observed.size();++i)
                    if(!self(self,observed[i],expected[i],tolerance))return false;
                return true;
            }
        };
        check(same(same,replay.displacement_mm,result.displacement_mm,1.e-7)&&
              same(same,replay.rotation_rad,result.rotation_rad,1.e-10)&&
              same(same,replay.reaction_N,result.reaction_N,.001)&&
              same(same,replay.reaction_Nmm,result.reaction_Nmm,1.)&&
              same(same,replay.axial_N,result.axial_N,.001)&&
              same(same,replay.arc_displacements,result.arc_displacements,1.e-7)&&
              same(same,replay.arc_rotations,result.arc_rotations,1.e-10)&&
              same(same,replay.end_moment_Nmm,result.end_moment_Nmm,1.)&&replay.hinged==result.hinged,
              "Load player response differs from direct solve");
        double total=0,moment=0,peak=0;
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            for(unsigned k=0;k<3;++k){
                const double motion=u*distributed.displacement_mm[i][k]+v*eccentric.displacement_mm[i][k];
                const double reaction=u*distributed.reaction_N[i][k]+v*eccentric.reaction_N[i][k];
                const double dx=std::abs(result.displacement_mm[i][k]-motion);
                const double dr=std::abs(result.reaction_N[i][k]-reaction);
                check(dx<1.e-7&&dr<.001,"Bridge history displacement or reaction differs from direct solve");
                worst_mm=std::max(worst_mm,dx);
                worst_N=std::max(worst_N,dr);
            }
            total+=result.reaction_N[i][1];
            moment+=mesh.nodes[i].z*(result.reaction_N[i][1]+direct.joints[i].force_N[1]);
            peak=std::max(peak,std::abs(result.displacement_mm[i][1]));
        }
        check(std::abs(total-a-b)<.01&&std::abs(moment)<10,"Bridge history equilibrium");
        for(std::size_t i=0;i<mesh.members.size();++i){
            const double axial=u*distributed.axial_N[i]+v*eccentric.axial_N[i];
            check(std::abs(axial-result.axial_N[i])<.001,"Bridge history axial force differs from direct solve");
            for(unsigned end=0;end<2;++end)for(unsigned k=0;k<3;++k){
                const double m=u*distributed.end_moment_Nmm[i][end][k]+v*eccentric.end_moment_Nmm[i][end][k];
                check(std::abs(m-result.end_moment_Nmm[i][end][k])<1.,"Bridge history end moment differs from direct solve");
            }
        }
        std::cout<<"Bridge cycle "<<t<<" s, sides "<<a<<", "<<b<<" N, peak vertical displacement "<<peak<<" mm\n";
    }
    auto heated=supports;
    for(auto& m:heated.sections)m.temperature={35.,12.e-6};
    heated.joints.back().rotation.moment_Nmm[0]=1.e6;
    LoadResponses combined(mesh,heated,*groups);
    for(const double force:{0.,-34000.,80000.}){
        auto direct=heated;
        for(std::size_t i=0;i<mesh.nodes.size();++i)
            if(direct.joints[i].force_N!=Vector{})direct.joints[i].force_N[1]=mesh.nodes[i].z<0?-force/5.:0.;
        const auto result=solve_frame(mesh,direct);
        const auto& replay=combined.evaluate(force,0.);
        for(std::size_t i=0;i<mesh.nodes.size();++i)for(int k=0;k<3;++k)
            check(std::abs(result.displacement_mm[i][k]-replay.displacement_mm[i][k])<1.e-7&&
                  std::abs(result.reaction_N[i][k]-replay.reaction_N[i][k])<.001,
                  "Thermal and moment loads must remain constant");
    }
    std::cout<<"Bridge history maximum nodal errors "<<worst_mm<<" mm and "<<worst_N<<" N\n";
}

// Two circular ribs, a triangulated deck and five transverse ties. All dimensions in mm.
void arch_bridge(const fs::path& file,bool create){
    if(create){
        check(!fs::exists(file),"Bridge example already exists");
        auto part=document::PartDocument::create_default();
        part.name="Arch Bridge 12 m";
        document::BodyHistoryGraph graph;
        (void)graph.create_body("Bridge");
        part.set_body_history(graph);
        auto rise=[](double x){return std::sqrt(8450.*8450.-(x-6000.)*(x-6000.))-5950.;};
        for(int row=0;row<3;++row){
            auto sk=sketcher::Sketch::create_default();
            auto owner=document::PartDocument::create_sketch_container();
            sk.owner_container_id=owner.id;
            sk.name=owner.name=std::array{"Rib A","Rib B","Deck"}[row];
            auto& place=owner.placement;
            if(row<2){
                place.z=row?1500.:-1500.;
                for(int i=0;i<6;++i){
                    const double x=2000.*i;
                    (void)sk.add_segment(x,0,x+2000,0);
                    (void)sk.add_arc(6000,-5950,x+2000,rise(x+2000),x,rise(x));
                    if(i)(void)sk.add_segment(x,0,x,rise(x));
                }
            }else{
                place.rotation_x=place.absolute_rotation_x=90;
                for(int i=0;i<=6;++i){
                    const double x=2000.*i,z=i%2?1500.:-1500.;
                    (void)sk.add_segment(x,-1500,x,1500);
                    if(i<6)(void)sk.add_segment(x,z,x+2000,-z);
                }
            }
            workspace::insert_new_sketch(part,std::move(sk),std::move(owner));
        }
        // Each straight tie is drawn in a horizontal plane through its two endpoints.
        for(int i=1;i<=5;++i){
            auto tie=sketcher::Sketch::create_default();
            auto base=document::PartDocument::create_sketch_container();
            tie.owner_container_id=base.id;
            tie.name=base.name="Tie "+std::to_string(i);
            base.placement.rotation_x=base.placement.absolute_rotation_x=90;
            base.placement.y=rise(2000.*i);
            (void)tie.add_segment(2000.*i,-1500,2000.*i,1500);
            workspace::insert_new_sketch(part,std::move(tie),std::move(base));
        }
        part.resolve_constructions();
        workspace::Workspace live;
        live.add_part(part);
        const auto lines=lines_of(live,part.document_id);
        const auto mesh=split(lines);
        std::cout<<mesh.nodes.size()<<" joints, "<<mesh.members.size()<<" members\n";
        check(mesh.nodes.size()==24&&mesh.members.size()==52,"Bridge connectivity");
        auto d=bindings(lines,mesh,true);
        d.frame=true;
        auto tube=[&](const char* name,double r,double inner){
            document::TrussProfile p;
            p.name=name;
            p.loops={{{r,0,0,0,2*std::numbers::pi}},{{inner,0,0,0,-2*std::numbers::pi}}};
            document::section_math::properties(p);
            d.profiles.push_back(p);
        };
        tube("CHS 219 x 8",109.5,101.5);
        tube("CHS 114 x 6",57,51);
        for(auto& m:d.sections){
            m.profile=m.sketch<2&&std::abs(mesh.nodes[m.first].x-mesh.nodes[m.second].x)>1.?1:2;
            const auto& p=d.profiles[m.profile-1];
            m.young_MPa=210000;
            m.area_mm2=p.area_mm2;
            m.bending={m.young_MPa/2.6,p.iy_mm4,p.iz_mm4,p.iy_mm4+p.iz_mm4,0};
        }
        for(unsigned id:{1u,2u}){
            for(unsigned k=0;k<mesh.nodes.size();++k){
                const auto p=mesh.nodes[k];
                auto& j=d.joints[k];
                const bool end=p.x<1||p.x>11999;
                j.fixed={p.x<1,end,end};
                if(!end&&std::abs(p.y)<1)j.force_N[1]=id==1?-10000.:(p.z<0?-20000.:0.);
            }
            part.sketch_trusses.emplace(id,d);
        }
        part.save(file);
    }
    const auto part=document::PartDocument::load(file);
    workspace::Workspace live;
    live.add_part(part);
    const auto lines=lines_of(live,part.document_id);
    const auto mesh=split(lines);
    check(mesh.nodes.size()==24&&mesh.members.size()==52&&part.sketch_trusses.size()==2,"Bridge readback");
    FrameResult distributed;
    Definition uniform;
    for(unsigned id:{1u,2u}){
        const auto d=bindings(lines,mesh,true,&part.sketch_trusses.at(id));
        auto a=solve_frame(mesh,d);
        const auto fine=solve_frame(mesh,d,1.25);
        double total=0,moment=0,peak=0,delta=0;
        for(unsigned k=0;k<mesh.nodes.size();++k){
            const auto r=a.reaction_N[k][1];
            total+=r;
            moment+=mesh.nodes[k].z*(r+d.joints[k].force_N[1]);
            peak=std::max(peak,std::abs(a.displacement_mm[k][1]));
            delta=std::max(delta,std::abs(a.displacement_mm[k][1]-fine.displacement_mm[k][1]));
        }
        std::cout<<"Bridge "<<id<<" vertical reactions "<<total<<" N, peak vertical displacement "
                 <<peak<<" mm, refinement delta "<<delta<<" mm\n";
        check(std::abs(total-1.e5)<.01&&std::abs(moment)<10&&peak>0&&delta<.005*peak,"Arch equilibrium or convergence");
        if(id==1){distributed=std::move(a);uniform=d;}
        else check_bridge_history(mesh,uniform,distributed,a);
    }
}
