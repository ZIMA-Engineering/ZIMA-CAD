// Roller follower with a fork, poppet, fixed guide and an axially driven return spring.
// Camshaft and roller axes are Z. Positive Y opens the valve, shortening the coil.
void valve_train(const std::filesystem::path& folder,const std::filesystem::path& spring_source={}){
    namespace fs=std::filesystem;
    const auto file=folder/"Valve-Train.asmz",spring_file=folder/"Spring.prtz";
    const bool create=!spring_source.empty();
    if(create){
        check(!fs::exists(folder),"Valve train destination already exists");
        cam_example(folder,true,true,FollowerContact::Roller,true);
        std::vector<kernel::BodyResult> boundaries;
        auto coil=document::PartDocument::load(spring_source,&boundaries);
        check(!boundaries.empty()&&coil.flexibility.size()==1,"Missing spring material or deformation");
        coil.document_id=document::PartDocument::create_default().document_id;
        coil.name="Spring";
        coil.body_color="#38ADBE";
        coil.save(spring_file,boundaries);
    }
    std::vector<kernel::BodyResult> coil_body;
    const auto coil=document::PartDocument::load(spring_file,&coil_body);
    if(create){
        auto doc=AssemblyDocument::load(file);
        auto& m=doc.mechanisms.front();
        doc.name="Valve Train";
        m.name="Valve Train 5 mm";
        auto append=[&](auto c,bool ground){
            c.grounded=ground;
            m.components.push_back({c.occurrence_id,ground,false});
            doc.components.push_back(std::move(c));
        };
        for(bool guide:{false,true}){
            auto part=document::PartDocument::create_default();
            part.name=guide?"Guide":"Valve";
            part.body_color=guide?"#65829D":"#CAD3DE";
            document::BodyHistoryGraph graph;
            (void)graph.create_body(part.name);
            auto add=[&](const std::string& name,sketcher::Sketch profile,double length,double y,double z,bool axial){
                auto feature=document::PartDocument::create_extrusion_container(profile.id);
                feature.name=name;
                feature.extrusion.length_forward=length;
                feature.placement.y=y;
                feature.placement.z=z;
                if(axial)feature.placement.rotation_x=feature.placement.absolute_rotation_x=-90.;
                profile.owner_container_id=feature.id;
                graph.insert({document::PartHistoryKind::Feature,feature.id});
                part.sketches.push_back(std::move(profile));
                part.history.push_back(std::move(feature));
            };
            auto disk=[&](const std::string& name,double start,double length,double radius,double bore=0.){
                auto sk=sketcher::Sketch::create_default();
                (void)sk.add_circle(0,0,radius);
                if(bore)(void)sk.add_circle(0,0,bore);
                add(name,std::move(sk),length,start,0,true);
            };
            if(guide){
                disk("Spring seat",0,3,13,3.2);
                disk("Stem guide",3,6,6,3.2);
            }else{
                disk("Spring retainer",10,3,12);
                disk("Stem",13,54,3);
                disk("Head",67,3,12);
                for(double z:{-4.25,2.25}){
                    auto fork=sketcher::Sketch::create_default();
                    (void)fork.add_segment(-2.5,0,-2.5,10);
                    (void)fork.add_segment(-2.5,10,2.5,10);
                    (void)fork.add_segment(2.5,10,2.5,0);
                    (void)fork.add_arc(0,0,-2.5,0,2.5,0);
                    add(z<0?"Fork A":"Fork B",std::move(fork),2,0,z,false);
                }
                auto pin=sketcher::Sketch::create_default();
                (void)pin.add_circle(0,0,1.5);
                add("Axle",std::move(pin),9,0,-4.5,false);
            }
            part.set_body_history(graph);
            part.resolve_constructions();
            kernel::OcctKernel kernel;
            const auto body=kernel.evaluate_history(part.kernel_operations());
            check(!body.empty()&&body.back().calculation_errors.empty(),"Valve or guide material missing");
            const auto path=folder/(part.name+".prtz");
            part.save(path,body);
            auto c=AssemblyDocument::create_part_occurrence(part.name,part.document_id,path,body.back());
            c.placement.y=guide?78.:25.;
            c.body_color=part.body_color;
            if(!guide){
                auto point=[](const auto& component)->MateReference{
                    return {MateReferenceKind::Point,InstancePath{{component.occurrence_id}},
                            component.source_document_id+":origin","origin:point"};
                };
                MechanismJoint lock;
                lock.kind=MechanismJointKind::Fixed;
                lock.name="Tappet";
                lock.references=MechanismReferencePair{point(c),point(doc.components.at(1))};
                m.joints.push_back(lock);
            }
            append(c,guide);
        }
        auto c=AssemblyDocument::create_part_occurrence(coil.name,coil.document_id,spring_file,coil_body.back());
        c.placement.y=78;
        c.placement.rotation_x=90;
        c.body_color="#38ADBE";
        const auto& spring=coil.flexibility.front();
        m.flexibility.push_back({c.occurrence_id,spring.id,spring.input_id,m.joints[1].id,-1});
        append(c,true);
        doc.synchronize_history();
        doc.save(file);
    }
    AssemblySession session(AssemblyDocument::load(file));
    auto& doc=session.document();
    check(doc.components.size()==5,"Valve train dependencies");
    const auto& m=doc.mechanisms.front();
    document::DocumentSession spring(coil,coil_body);
    document::DocumentSession cam(document::PartDocument::load(folder/"ArcCam.prtz"));
    document::DocumentSession roller(document::PartDocument::load(folder/"Roller.prtz"));
    std::array<FlexibleMotionSource,1> sources{{{m.flexibility.at(0),&spring}}};
    PreparedSpatialMotion motion(session,m.id,sources,false,{},{&roller,&cam});
    const auto before=kernel::body_calculation_count.load();
    double high=0;
    for(int i=0;i<=720;++i){
        const auto a=i*std::numbers::pi/360;
        check(motion.move_to(session,a).valid(),"Valve movement rejected");
        const auto h=pear_height(a,true,FollowerContact::Roller,5);
        high=std::max(high,h);
        near(motion.body_poses()[1].point({}),{0,h,0});
        near(motion.body_poses()[2].point({0,67,0}),{0,h+67,0});
        near(motion.body_poses()[3].point({}),{0,78,0});
        const auto& body=*motion.flexible_occurrences().front().motion;
        check(std::abs(body.coordinate()+h-25.)<1e-7,"Valve compression disagrees with lift");
        near(motion.body_poses()[4].point(body.moving_attachment().translation),{0,h+13,0});
    }
    check(std::abs(high-30)<1.e-7&&before==kernel::body_calculation_count.load()&&!session.can_undo(),"Valve travel or playback mutated material");
    std::cout<<"Valve train 721 poses, peak lift 5 mm, no material rebuilds\n";
}
