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
    heated.gravity={true,7850.,9.80665,-85.,13.};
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

Definition weight_example(const Mesh& mesh,Definition d,double g){
    for(auto& j:d.joints)j.force_N={};
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto& m=mesh.members[i];
        const auto a=mesh.nodes[m.a],b=mesh.nodes[m.b];
        if(std::abs(a.y-b.y)>1.&&a.x==b.x&&a.z==b.z)d.sections[i].cable_initial_N=0.;
    }
    d.gravity={true,7850.,g,-95.,0.};
    return d;
}
void check_bridge_cables(const Mesh& mesh,const Definition& uniform){
    CableForces hangers;
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto& m=mesh.members[i];
        const auto a=mesh.nodes[m.a],b=mesh.nodes[m.b];
        if(std::abs(a.y-b.y)>1.&&a.x==b.x&&a.z==b.z)hangers.emplace(i,0.);
        if(m.arc.sweep)rejected([&]{solve_cables(mesh,uniform,{{i,0.}});});
    }
    check(hangers.size()==10,"Arch hangers");
    const double mass=member_mass_kg(mesh,uniform);
    // Independent takeoff from the two nominal CHS sizes, two circular
    // ribs and bottom chords, ten hangers, twelve ties and six diagonals.
    double small=12.*3000.+6.*std::hypot(2000.,3000.);
    for(int i=-2;i<=2;++i)small+=2.*(std::sqrt(8450.*8450.-4000000.*i*i)-5950.);
    const double large=24000.+4.*8450.*std::asin(6000./8450.);
    const double expectedKg=7850.e-9*std::numbers::pi*(large*211.*8.+small*108.*6.);
    check(std::abs(mass-expectedKg)<1.e-7,"Bridge nominal tube mass");
    check(std::abs(mass-natural_modes(mesh,uniform,7850.,1).mass_kg)<1.e-7,"Bridge exact arc mass");
    double earth=0.;
    for(auto g:{9.80665,3.71}){
        const auto weighted=weight_example(mesh,uniform,g);
        const auto r=solve_frame(mesh,weighted);
        check(r.cables==hangers,"Bridge gravity hangers");
        const auto fine=solve_frame(mesh,weighted,1.25);
        Vector reactions{};
        double peak=0.,error=0.;
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            for(int k=0;k<3;++k)reactions[k]+=r.reaction_N[i][k];
            peak=std::max(peak,std::abs(r.displacement_mm[i][1]));
            error=std::max(error,std::abs(r.displacement_mm[i][1]-fine.displacement_mm[i][1]));
        }
        const auto tilt=5.*std::numbers::pi/180.;
        check(std::abs(reactions[0]-mass*g*std::sin(tilt))<.001&&std::abs(reactions[1]-mass*g*std::cos(tilt))<.001&&
              std::abs(reactions[2])<.001&&error<.01,"Tilted bridge self-weight balance and arc convergence");
        if(!earth)earth=peak;
        else check(std::abs(peak/earth-g/9.80665)<1.e-7,"Gravity acceleration scaling");
        std::cout<<"Bridge gravity "<<g<<" m/s^2, "<<mass<<" kg, "<<mass*g<<" N, reactions "<<reactions[0]<<" "
                 <<reactions[1]<<" N, peak "<<peak<<" mm, refinement "<<error<<" mm\n";
    }
    for(double force:{-10000.,30000.}){
        auto d=uniform;
        // Reverse the central load on one side of the deck.
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            const auto p=mesh.nodes[i];
            if(p.z<0&&std::abs(p.x-6000.)<1.&&std::abs(p.y)<1.)d.joints[i].force_N[1]=force;
        }
        const auto before=d;
        const auto r=solve_cables(mesh,d,hangers);
        const auto fine=solve_cables(mesh,d,hangers,1.25);
        check(d==before&&r.cables==hangers,"Cable run changed study");
        double balance=0.,moment=0.,peak=0.,max_tension=0.,error=0.;
        int slack=0;
        for(std::size_t i=0;i<mesh.nodes.size();++i){
            const auto v=r.reaction_N[i][1]+d.joints[i].force_N[1];
            balance+=v;
            moment+=v*mesh.nodes[i].z;
            peak=std::max(peak,std::abs(r.displacement_mm[i][1]));
            error=std::max(error,std::abs(r.displacement_mm[i][1]-fine.displacement_mm[i][1]));
        }
        for(const auto& [i,tension]:hangers){
            const auto& m=mesh.members[i];
            const auto& section=d.sections[i];
            const double length=mesh.nodes[m.b].y-mesh.nodes[m.a].y;
            const double strain=(r.displacement_mm[m.b][1]-r.displacement_mm[m.a][1])/length;
            const double expected=std::max(0.,strain*section.young_MPa*section.area_mm2);
            check(r.axial_N[i]>=0.&&std::abs(r.axial_N[i]-expected)<1.e-5&&
                  r.end_moment_Nmm[i]==std::array<Vector,2>{},"Unilateral constitutive law");
            const auto mid=app::wire_results::sample(mesh,r,{true,unsigned(i),.5});
            check(std::abs(mid.x-.5*(r.displacement_mm[m.b][0]+r.displacement_mm[m.a][0]))<1.e-10,"Cable bending in sampling");
            if(r.axial_N[i]==0.)++slack;
            max_tension=std::max(max_tension,r.axial_N[i]);
        }
        std::cout<<"Bridge cable load "<<force<<" N, slack "<<slack<<", largest tension "<<max_tension
                 <<" N, max vertical displacement "<<peak<<" mm, refinement "<<error<<" mm, residual "<<balance<<" N\n";
        check(std::abs(balance)<.01&&std::abs(moment)<10.&&error<.005*peak&&
              (force>0.?slack>0:slack==0),"Cable equilibrium or convergence");
    }
}

// Two circular ribs, a triangulated deck and five transverse ties. All dimensions in mm.
void arch_bridge(const fs::path& file,bool create,bool gravity=false){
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
        if(gravity){
            part.name="Arch Bridge 12 m - 5 deg - Earth and Mars";
            for(auto& [id,study]:part.sketch_trusses)
                study=weight_example(mesh,study,id==1?9.80665:3.71);
        }
        part.save(file);
    }
    const auto part=document::PartDocument::load(file);
    workspace::Workspace live;
    live.add_part(part);
    const auto lines=lines_of(live,part.document_id);
    const auto mesh=split(lines);
    check(mesh.nodes.size()==24&&mesh.members.size()==52&&part.sketch_trusses.size()==2,"Bridge readback");
    if(gravity){
        for(const auto& [id,study]:part.sketch_trusses){
            const auto rebound=bindings(lines,mesh,true,&study);
            check(rebound.gravity==document::MemberGravity{true,7850.,id==1?9.80665:3.71,-95.,0.},
                  "Bridge self-weight readback");
            const auto r=solve_frame(mesh,rebound);
            double ry=0.,peak=0.;
            for(auto v:r.reaction_N)ry+=v[1];
            for(auto v:r.displacement_mm)peak=std::max(peak,std::abs(v[1]));
            check(r.cables.size()==10&&std::abs(ry-member_mass_kg(mesh,study)*study.gravity.acceleration_m_s2*
              std::cos(5.*std::numbers::pi/180.))<.001,"Saved gravity bridge");
            std::cout<<"Reopened gravity study "<<id<<" vertical reactions "<<ry<<" N, displacement "<<peak<<" mm\n";
        }
        return;
    }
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
    check_bridge_cables(mesh,uniform);
    const auto basis=harmonic_basis(mesh,uniform,7850.);
    for(const bool opposite:{false,true}){
        std::vector<Vector> forces;
        for(std::size_t j=0;j<mesh.nodes.size();++j)
            forces.push_back({0.,uniform.joints[j].force_N[1]*(opposite&&mesh.nodes[j].z>0?-.01:.01),0.});
        const HarmonicLoad load(basis,forces);
        const auto peak=load.sweep(.02).maximum;
        std::cout<<"Bridge harmonic "<<opposite<<" peak "<<peak.Hz<<" Hz, "<<peak.mm<<" mm\n";
        // Full SI eigensystem (1742 DOFs), independently assembled with
        // four-point Gauss mass integration. Compare physical amplitudes.
        check(std::abs(load.at(0.,.02).peak_mm-(opposite?.01512786:.01346544))<1.e-7&&
              std::abs(peak.Hz-(opposite?9.295679:24.095738))<.001&&
              std::abs(peak.mm/(opposite?.30167634:.34117991)-1.)<.0001,"Bridge resonance");
        check(std::abs(load.at(29.57245411,.02).peak_mm/(opposite?.24170157:.05165324)-1.)<.002,
              "Bridge upper band");
    }
    const auto modes=natural_modes(mesh,uniform,7850.);
    const auto fine=natural_modes(mesh,uniform,7850.,6,12,1.25);
    std::cout<<"Modal bridge "<<modes.mass_kg<<" kg, "<<modes.mesh.nodes.size()<<" stations\n";
    // Twelve 2 m deck chords, two circular ribs, ten posts, twelve
    // transverse ties and six diagonal braces. Independent length sum.
    double posts=0.;
    for(int x=-4000;x<=4000;x+=2000)posts+=2.*(std::sqrt(8450.*8450.-double(x)*x)-5950.);
    const double rib=4.*8450.*std::asin(6000./8450.);
    const double expected=7850.e-9*std::numbers::pi*((24000.+rib)*(109.5*109.5-101.5*101.5)+
        (posts+36000.+6.*std::hypot(2000.,3000.))*(57.*57.-51.*51.));
    check(std::abs(modes.mass_kg-expected)<1.e-6&&std::abs(fine.mass_kg-expected)<1.e-6,"Bridge mass");
    check(modes.modes.size()==6&&fine.modes.size()==6,"Bridge mode count");
    // Independent SI model with four-point Gauss mass integration and
    // shift-invert Lanczos, using the same four corner supports and mesh.
    constexpr double reference[]{9.29907746,14.49840528,15.85734261,21.19935599,24.10130915,29.57245411};
    // Physical shape checks are sign-independent. The crown sways in
    // mode one. The two sides move together in mode five and twist in six.
    const auto at=[&](unsigned mode,double y,double z){
        for(std::size_t n=0;n<mesh.nodes.size();++n){
            const auto& p=mesh.nodes[n];
            if(std::hypot(p.x-6000.,p.y-y,p.z-z)<1.e-6)return modes.modes[mode].translation[n];
        }
        throw std::runtime_error("Missing bridge midpoint");
    };
    const auto crown=at(0,2500.,1500.);
    check(std::abs(crown[2])>10.*std::hypot(crown[0],crown[1])&&
          crown[2]*at(0,2500.,-1500.)[2]>0.,"First shape must sway laterally");
    check(at(4,0.,1500.)[1]*at(4,0.,-1500.)[1]>0.&&at(5,0.,1500.)[1]*at(5,0.,-1500.)[1]<0.,
          "Bridge bending and twist have different phase relationships");
    for(unsigned i=0;i<6;++i){
        const auto& m=modes.modes[i];
        const auto f=fine.modes[i].frequency_Hz;
        std::cout<<"Bridge mode "<<i+1<<" = "<<m.frequency_Hz<<" Hz, refined "<<f<<" Hz, residual "<<m.relative_residual<<"\n";
        check(std::abs(m.frequency_Hz/reference[i]-1.)<1.e-6,"Frequency disagrees with independent bridge model");
        check(m.frequency_Hz>0.&&(!i||m.frequency_Hz>=modes.modes[i-1].frequency_Hz)&&
              std::abs(m.frequency_Hz/f-1.)<.005&&m.relative_residual<=1.e-7,"Bridge mode convergence");
        for(unsigned j=0;j<mesh.nodes.size();++j)for(int k=0;k<3;++k)
            if(uniform.joints[j].fixed[k])check(m.translation[j][k]==0.,"Moving support in bridge mode");
    }
}
