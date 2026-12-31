// Optional, isolated examples for timing and visual inspection. Each section
// is an ordinary downstream extrusion so the original feature stays editable.
void infill_examples(const kernel::OcctKernel& engine,const fs::path& out){
    fs::create_directories(out);
    for(int index=0;index<4;++index){
        const auto name=std::array{"01-Panel","02-Flange","03-Housing","04-Dome"}[index];
        auto part=document::PartDocument::create_default();
        part.name=name;
        const auto body=part.body_history.create_body("Body");
        const auto add=[&](document::HistoryContainer c,const std::string& label){
            c.name=label;
            part.insert_history_entry(document::PartHistoryKind::Feature,c.id);
            part.history.push_back(std::move(c));
        };
        const auto bore=[&](double x,double y,double z,double r,double h){
            auto c=test::circular_feature(part,r,h);
            c.placement.x=x;c.placement.y=y;c.placement.z=z;
            c.combine_mode=document::CombineMode::Subtract;
            add(c,"Bore "+std::to_string(part.history.size()));
        };
        if(index==0)add(test::rectangular_feature(part,{100,70,20}),"Panel");
        if(index==1){
            auto disk=test::circular_feature(part,45,20);
            disk.placement.z=-10.;add(disk,"Flange");
            bore(0,0,-12,11,24);
            for(double x:{-23.,23.})for(double y:{-23.,23.})bore(x,y,-12,4,24);
        }
        if(index==2){
            const auto base=test::rectangular_feature(part,{96,64,32});
            add(base,"Housing");
            auto fillet=document::PartDocument::create_fillet_container({
                {base.id,test::profile_key(part,base,"edge:x_max:y_min:z_max--x_max:y_min:z_min"),{}},
                {base.id,test::profile_key(part,base,"edge:x_min:y_min:z_max--x_min:y_min:z_min"),{}}});
            fillet.edge_treatment.primary_size=9.;add(fillet,"Corner rounds");
            auto pocket=test::rectangular_feature(part,{30,26,16});
            pocket.combine_mode=document::CombineMode::Subtract;pocket.placement.z=10.;
            add(pocket,"Blind pocket");
            bore(-30,0,-20,6.,40);bore(30,0,-20,6.,40);
            bore(30,15,-20,6.,40);
        }
        if(index==3){
            add(test::spherical_feature(part,36.),"Round body");
            bore(4,0,-40,9,80);
            bore(-16,0,6,6,34);
        }
        auto f=document::PartDocument::create_shell_container();
        f.feature_kind=document::FeatureKind::Infill;
        f.infill={kernel::InfillPattern::Honeycomb,2.,1.2,12.};
        f.placement.absolute_rotation_z=index*7.;
        if(index==3)f.placement.absolute_rotation_y=14.;
        auto input=workspace::calculate_part_with_resolved_references(engine,part);
        const auto initial_volume=test::measured_volume(engine,input.back());
        add(f,"Honeycomb");
        const auto start=std::chrono::steady_clock::now();
        auto results=workspace::calculate_part_with_resolved_references(engine,part,&input);
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        const double volume=test::measured_volume(engine,results.back());
        std::cout<<name<<" infill_ms="<<ms<<" before="<<initial_volume<<" after="<<volume<<std::endl;
        for(const auto& [id,reason]:results.back().calculation_errors)std::cerr<<id<<" "<<reason<<std::endl;
        if(volume>=initial_volume||volume<=0.||!results.back().calculation_errors.empty())continue;
        auto save=[&](const std::string& suffix,auto& cache){
            const auto path=out/(std::string(name)+suffix+".prtz");
            require(!fs::exists(path),"Example path exists");
            static_cast<void>(workspace::refresh_save_properties(part,cache));
            part.save(path,cache);
            std::vector<kernel::BodyResult> opened;
            auto copy=document::PartDocument::load(path,&opened);
            require(copy.find_container(f.id)&&copy.find_container(f.id)->infill==f.infill&&
                    !opened.empty()&&opened.back().calculation_errors.empty(),"Invalid reloaded example");
            near(test::measured_volume(engine,opened.back()),test::measured_volume(engine,cache.back()));
            if(suffix.empty()){
                const kernel::OcctKernel fresh;
                const auto regenerated=workspace::calculate_part_with_resolved_references(fresh,copy);
                require(!regenerated.empty()&&regenerated.back().calculation_errors.empty(),"Infill regeneration failed");
                near(test::measured_volume(fresh,regenerated.back()),volume);
            }
        };
        save("",results);
        part.document_id=document::PartDocument::create_default().document_id;
        part.name+="-Cutaway";
        auto section=test::rectangular_feature(part,{140,140,80});
        section.combine_mode=document::CombineMode::Subtract;section.placement.z=40.;
        add(section,"Cutaway");
        auto cut=workspace::calculate_part_with_resolved_references(engine,part,&results);
        require(cut.back().calculation_errors.empty()&&test::measured_volume(engine,cut.back())<volume,"Sample section failed");
        save("-Cutaway",cut);
    }
    for(const auto* name:{"01-Panel","02-Flange","03-Housing","04-Dome"})
        require(fs::exists(out/(std::string(name)+"-Cutaway.prtz")),"Missing sample");
}
