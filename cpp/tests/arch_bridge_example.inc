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
    for(unsigned id:{1u,2u}){
        const auto d=bindings(lines,mesh,true,&part.sketch_trusses.at(id));
        const auto a=solve_frame(mesh,d),fine=solve_frame(mesh,d,1.25);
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
    }
}
