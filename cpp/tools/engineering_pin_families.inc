// Called from engineering_families.cpp. The individual Parts are the
// reference geometry. Generation writes only to a separate staging tree.
namespace pin_families {
struct Reference {
    fs::path file;
    std::string name;
    double diameter;
};

using Group=std::vector<Reference>;
using Groups=std::map<fs::path,Group>;

Groups catalogue(const fs::path& root) {
    Groups groups;
    for(const auto& section:{"01-CLEVIS","02-RETAINERS","03-DOWELS"}) {
        const bool ring=std::string_view(section)=="02-RETAINERS";
        for(const auto& folder:fs::directory_iterator(root/section)) {
            if(!folder.is_directory())continue;
            const auto leaf=folder.path().filename();
            if(ring&&leaf!="04-E-CLIPS"&&leaf!="05-SHAFTS"&&leaf!="06-BORES")continue;
            for(const auto& file:fs::directory_iterator(folder)) {
                if(file.path().extension()!=".prtz")continue;
                const auto name=file.path().stem().string();
                if(name.ends_with("-generated"))continue;
                const auto mark=name.rfind("-D"),cross=name.find('x',mark);
                require(mark!=std::string::npos&&cross!=std::string::npos,"Unexpected catalogue size "+name);
                const auto series=name.substr(0,ring?mark:cross);
                groups[fs::path(section)/leaf/(series+"-generated.prtz")].push_back(
                    {file.path(),name,std::stod(name.substr(mark+2,cross-mark-2))});
            }
        }
    }
    for(auto& [key,items]:groups) {
        const auto size=[](const Reference& r){
            return std::pair{r.diameter,std::stod(r.name.substr(r.name.rfind('x')+1))};
        };
        std::ranges::sort(items,{},size);
    }
    return groups;
}

bool close(double x,double y) {
    return std::abs(x-y)<=1e-7*std::max({1.,std::abs(x),std::abs(y)});
}
void compare_profile(const sketcher::Sketch& model,const sketcher::Sketch& ref) {
    require(model.plane==ref.plane&&close(model.plane_offset,ref.plane_offset)&&
        model.segments.size()==ref.segments.size()&&model.arcs.size()==ref.arcs.size(),
        "Profile topology or plane changed");
    const auto point=[](const sketcher::Sketch& s,const std::string& id)->const auto& {
        auto p=std::ranges::find(s.points,id,&sketcher::SketchPoint::id);
        require(p!=s.points.end(),"Profile point missing");
        return *p;
    };
    const auto same_point=[&](const std::string& a,const std::string& b) {
        const auto& p=point(model,a);
        const auto& q=point(ref,b);
        require(std::hypot(p.x-q.x,p.y-q.y)<1.e-6,"Profile point moved");
    };
    for(std::size_t i=0;i<ref.segments.size();++i) {
        const auto& a=model.segments[i];const auto& b=ref.segments[i];
        require(a.construction==b.construction&&a.centerline==b.centerline,"Segment role changed");
        same_point(a.first_point_id,b.first_point_id);
        same_point(a.second_point_id,b.second_point_id);
    }
    for(std::size_t i=0;i<ref.arcs.size();++i) {
        const auto& a=model.arcs[i];const auto& b=ref.arcs[i];
        same_point(a.center_point_id,b.center_point_id);
        same_point(a.start_point_id,b.start_point_id);
        same_point(a.end_point_id,b.end_point_id);
        require(close(a.radius,b.radius)&&close(a.end_angle-a.start_angle,b.end_angle-b.start_angle),
            "Profile arc changed");
    }
    std::size_t holes=0;
    for(const auto& circle:model.circles)if(!circle.construction) {
        require(holes<ref.circles.size(),"Unexpected hole");
        const auto& other=ref.circles[holes++];
        same_point(circle.center_point_id,other.center_point_id);
        require(close(circle.radius,other.radius),"Hole radius changed");
    }
    require(holes==ref.circles.size(),"Missing hole");
}

void compare(const Part& model,const std::vector<kernel::BodyResult>& bodies,const Reference& r) {
    std::vector<kernel::BodyResult> reference;
    const auto original=Part::load(r.file,&reference);
    require(!reference.empty(),"No reference solid");
    const double volume=check_mass(model,bodies);
    auto actual=bodies.back();
    engine.ensure_body_properties(actual);
    engine.ensure_body_properties(reference.back());
    require(close(volume,reference.back().volume)&&close(actual.surface_area,reference.back().surface_area),
        "Volume or surface area changed");
    require(thread_names(model)==thread_names(original),"Thread designation changed");
    for(const auto& key:{"standard","material","stock","mass"})
        require(model.user_parameters.at(key)==original.user_parameters.at(key),
            std::string("Changed ")+key+" "+model.user_parameters.at(key)+" expected "+original.user_parameters.at(key));
    require(model.physical_parameters.at("MASS_DENSITY")==original.physical_parameters.at("MASS_DENSITY"),
        "Material density changed");
    std::size_t i=0;
    for(const auto& f:model.history)if(!f.suppressed) {
        require(i<original.history.size()&&original.history[i].feature_kind==f.feature_kind,"Unexpected operation");
        const auto& other=original.history[i++];
        if(f.feature_kind!=document::FeatureKind::Feature)continue;
        const auto& a=f.feature;const auto& b=other.feature;
        require(a.symmetric==b.symmetric,"Profile symmetry changed");
        for(int side=0;side!=2;++side)
            require(a.sides[side].operation==b.sides[side].operation&&
                close(a.sides[side].length,b.sides[side].length)&&
                close(a.sides[side].angle_degrees,b.sides[side].angle_degrees),"Profile extent changed");
        auto src=std::ranges::find(original.sketches,b.sketch_id,&sketcher::Sketch::id);
        auto dst=std::ranges::find(model.sketches,a.sketch_id,&sketcher::Sketch::id);
        require(src!=original.sketches.end()&&dst!=model.sketches.end(),"Missing owned Sketch");
        compare_profile(*dst,*src);
    }
    require(i==original.history.size(),"Missing operation");
}

document::FamilyTable lengths(const Group& group) {
    // At a given nominal diameter the opening, thread, taper and end
    // treatment follow the same rules. Keep the existing driving Relations.
    std::vector<Member> members;
    for(const auto& r:group)members.push_back(measure(r.file.string()));
    const auto base=Part::load(group.front().file);
    std::set<std::string> driven;
    std::string length;
    std::istringstream program(base.relations);
    for(std::string line;std::getline(program,line);) {
        std::istringstream input(line);
        std::string symbol;
        if(!(input>>symbol))continue;
        driven.insert(symbol);
        // Keep the editable length even for a diameter with a single stock size.
        if(symbol=="stock"&&group.size()==1) {
            std::string token;
            while(input>>token)length=token;
            require(members.front().refs.contains(length),"Missing stock length dimension");
        }
    }
    document::FamilyTable table;
    for(const auto& [key,ref]:members.front().refs) {
        if(driven.contains(key))continue;
        bool varies=false;
        for(const auto& m:members) {
            const auto& col=m.refs.at(key);
            require(col.binding.semantic_key.starts_with("dimension:")||
                col.binding.semantic_key==ref.binding.semantic_key,"Different dimension type");
            if(!close(std::stod(col.value),std::stod(ref.value)))varies=true;
        }
        if(!varies&&key!=length)continue;
        table.columns.push_back(key);
        table.bindings[key]=ref.binding;
    }
    require(!table.columns.empty(),"Missing length column");
    for(std::size_t i=0;i<group.size();++i) {
        document::FamilyInstance row;
        row.name=group[i].name;
        for(const auto& key:table.columns)row.values[key]=members[i].refs.at(key).value;
        table.instances.push_back(std::move(row));
    }
    return table;
}

// The seated outlines have fixed, non-similar reliefs. A feature choice
// keeps the actual contact curves, while a common nominal reference and
// half-thickness publish stock through ordinary native Relations.
document::FamilyTable rings(Part& base,const Group& group) {
    require(base.history.size()==1&&base.sketches.size()==1,"Expected a single ring profile");
    auto& sketch=base.sketches.front();
    const auto circle=sketch.add_circle(0,0,group.front().diameter/2,true);
    const auto center=sketch.circles.back().center_point_id;
    sketch.set_point_fixed(center,true);
    auto nominal=sketch.create_circle_diameter_dimension(circle);
    sketch.apply_dimension(nominal);
    const auto owner=sketch.id;
    for(std::size_t i=0;i<group.size();++i) {
        if(i) {
            auto source=Part::load(group[i].file);
            require(source.history.size()==1&&source.sketches.size()==1,"Unexpected ring feature");
            base.sketches.push_back(std::move(source.sketches.front()));
            base.history.push_back(std::move(source.history.front()));
            base.insert_history_entry(document::PartHistoryKind::Feature,base.history.back().id);
        }
        base.history.back().name=group[i].name;
        base.history.back().suppressed=i!=0;
        base.sketches.back().name="Seated profile "+std::to_string(i+1);
    }
    base.synchronize_dimension_identifiers();
    document::FamilyTable table;
    const auto add=[&](document::FamilyColumn binding) {
        const auto key=base.dimension_identifiers.identifier(binding.owner_id,binding.semantic_key);
        require(!key.empty(),"Missing reference dimension");
        table.columns.push_back(key);
        table.bindings[key]=binding;
        return key;
    };
    const auto diameter=add({"dimension",owner,"dimension:"+nominal.id});
    const auto height=add({"dimension",base.history.front().id,"parameter:side0_length"});
    base.relations="mass = model.mass\nstock = \"Ø\" & "+diameter+" & \"x\" & (2 * "+height+")\n";
    for(std::size_t i=0;i<group.size();++i) {
        const auto& f=base.history[i];
        const auto key=f.name;
        table.columns.push_back(key);
        table.bindings[key]={"feature",f.id,{}};
        if(i) {
            const auto dim=base.dimension_identifiers.identifier(f.id,"parameter:side0_length");
            require(!dim.empty(),"Missing profile length");
            base.relations+=dim+" = "+height+"\n";
        }
    }
    for(std::size_t i=0;i<group.size();++i) {
        document::FamilyInstance row;
        row.name=group[i].name;
        row.values[diameter]=std::to_string(group[i].diameter);
        row.values[height]=std::to_string(base.history[i].feature.sides[0].length);
        for(std::size_t k=0;k<group.size();++k)row.values[base.history[k].name]=i==k?"yes":"no";
        table.instances.push_back(std::move(row));
    }
    return table;
}

void generate_group(const Group& group,const fs::path& out,bool ring) {
    Part base=Part::load(group.front().file);
    base.name=out.stem().string();
    base=Part::from_serialized(base.serialized({},{kernel::make_stable_id(),{},out}));
    const auto id=base.document_id;
    auto table=ring?rings(base,group):lengths(group);
    workspace::Workspace live;
    live.add_part(std::move(base));
    static_cast<void>(workspace::set_family_table(live,id,table));
    calculate(live,id);
    auto& session=live.open_part(id)->session;
    compare(session.document(),session.calculated_boundaries(),group.front());
    fs::create_directories(out.parent_path());
    session.document().save(out,session.calculated_boundaries());
}
void verify_group(const Group& group,const fs::path& file) {
    std::vector<kernel::BodyResult> bodies;
    auto generic=Part::load(file,&bodies);
    compare(generic,bodies,group.front());
    const auto id=generic.document_id;
    auto table=document::parse_family_table(generic.family_table);
    require(table.instances.size()==group.size(),"Wrong count of Family members");
    for(const auto& r:group)try {
        workspace::Workspace live;
        live.add_part(generic);
        const auto code=workspace::open_family_instance(live,engine,id,r.name,false);
        const auto& session=live.open_part(code)->session;
        compare(session.document(),session.calculated_boundaries(),r);
    } catch(const std::exception& e){throw std::runtime_error(r.name+" "+e.what());}
}
int run(const fs::path& source,const fs::path& stage,const std::string& filter,bool verify_only) {
    int passed=0,rows=0,errors=0;
    for(const auto& [name,group]:catalogue(source))try {
        if(!filter.empty()&&name.generic_string().find(filter)==std::string::npos)continue;
        const auto out=stage/name;
        if(!verify_only) {
            require(!fs::exists(out),"Use a fresh staging directory");
            generate_group(group,out,*name.begin()=="02-RETAINERS");
        }
        verify_group(group,out);
        ++passed;
        rows+=static_cast<int>(group.size());
        std::cout<<name.generic_string()<<" "<<group.size()<<" passed"<<std::endl;
    } catch(const std::exception& e){
        ++errors;
        std::cerr<<name.generic_string()<<" FAILED "<<e.what()<<std::endl;
    }
    std::cout<<passed<<" families, "<<rows<<" rows, "<<errors<<" errors\n";
    return passed&&!errors?0:1;
}
} // namespace pin_families
