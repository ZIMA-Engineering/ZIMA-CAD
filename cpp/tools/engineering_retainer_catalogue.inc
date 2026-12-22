// Native, editable factory Parts. Source dimensions and planar wires are
// prepared by tools/retainer_catalogue.py in millimetres.
namespace retainers {
using Record=nlohmann::json;

Names description(const std::string& folder) {
    if(folder=="02-CLIPS")return labels({"Pružná pojistka čepu","Grooved pin clip","Federstecker für Bolzen mit Nut",
        "Agrafe pour axe rainuré","Пружинный фиксатор пальца","Fermo per perno scanalato","Zawleczka do sworznia z rowkiem"});
    if(folder=="03-WIRE")return labels({"Drátový pojistný kroužek","Wire retaining ring","Runddraht-Sprengring",
        "Anneau d’arrêt en fil","Проволочное стопорное кольцо","Anello di arresto in filo","Pierścień osadczy z drutu"});
    if(folder=="07-PLATES")return labels({"Pojistná deska hřídele","Shaft retaining plate","Wellensicherungsscheibe",
        "Plaque d’arrêt d’arbre","Стопорная шайба вала","Piastra di arresto per albero","Płytka ustalająca wału"});
    if(folder=="08-PIN-CLIPS")return labels({"Přídržka čepu","Pin retaining plate","Bolzenhalter",
        "Plaquette d’arrêt d’axe","Стопорная планка пальца","Piastrina di arresto per perno","Płytka ustalająca sworznia"});
    if(folder=="11-DIN-11024")return labels({"Dvojitá pérová závlačka","Double coil R-clip","Doppelter Federstecker",
        "Goupille bêta double","Двойной пружинный шплинт","Copiglia elastica doppia","Zawleczka sprężynowa podwójna"});
    require(folder=="12-R-CLIPS","Unknown series");
    return labels({"Jednoduchá pružná závlačka","Single coil R-clip","Einfacher Federstecker",
        "Goupille bêta simple","Одинарный пружинный шплинт","Copiglia elastica semplice","Zawleczka sprężynowa pojedyncza"});
}

void revolve(Model& m,double a,double b,double c,double d,double degrees) {
    const auto id=m.sketch().add_segment(a,b,c,d,1e-8,true);
    m.sketch().set_segment_centerline(id,true);
    auto& def=m.feature().feature;
    def.axis_segment_id=id;
    def.sides[0].operation=Operation::Revolution;
    def.sides[0].angle_degrees=degrees;
}

void profile(Model& m,const std::vector<std::pair<double,double>>& points) {
    auto from=points.back();
    for(const auto& to:points) {
        static_cast<void>(m.sketch().add_segment(from.first,from.second,to.first,to.second));
        from=to;
    }
}

void keeper(Model& m,const Record& r) {
    const double x=r.at("width").get<double>()/2,y=r.at("height").get<double>()/2;
    auto& f=m.add("Plate",Plane::XY,0);
    f.feature.symmetric=true;
    f.feature.sides[0].length=r.at("thickness").get<double>()/2;
    profile(m,{{-x,-y},{x,-y},{x,y},{-x,y}});
    for(int dir:{-1,1})static_cast<void>(m.sketch().add_circle(
        dir*r.at("pitch").get<double>()/2,0,r.at("hole").get<double>()/2));
}

void plate(Model& m,const Record& r) {
    const double radius=r.at("outer").get<double>()/2,z=r.at("chamfer"),s=r.at("thickness");
    m.add("Disc",Plane::XZ,0);
    profile(m,{{0,0},{radius-z,0},{radius,-z},{radius,-s},{0,-s}});
    revolve(m,0,-s-1,0,1,360);
    auto& f=m.add("Holes",Plane::XY,0);
    f.combine_mode=document::CombineMode::Subtract;
    f.feature.sides[0].length=s;
    for(const auto& h:r.at("holes"))
        static_cast<void>(m.sketch().add_circle(h[0],h[1],h[2].get<double>()/2));
}

void spring(Model& m,const Record& r) {
    const double radius=r.at("wire").get<double>()/2;
    const double pitch=r.value("pitch",0.);
    if(pitch>0) {
        // Two inclined semicircles share a tangent parallel to X at each
        // junction. They advance the second turn clear of the straight leg.
        const double R=r.at("eye"),q=pitch/4;
        const double start=-r.at("offset").get<double>();
        const double mid=(start-2*q)/2,step=mid-start;
        auto& leg=m.add("Pin",Plane::YZ,0);
        static_cast<void>(m.sketch().add_circle(0,start,radius));
        leg.feature.sides[0].length=r.at("length");
        m.add("Eye 1",Plane::YZ,0);
        static_cast<void>(m.sketch().add_circle(0,start,radius));
        revolve(m,R-step,mid+R,R+step,mid-R,180);
        m.feature().feature.reversed_sides=true;
        m.add("Eye 2",Plane::YZ,0);
        static_cast<void>(m.sketch().add_circle(2*R,-2*q,radius));
        revolve(m,R+q,-q+R,R-q,-q-R,180);
    }
    auto& sweep=m.part.history.emplace_back(Part::create_sweep2d_container());
    sweep.name="Wire";
    m.part.insert_history_entry(document::PartHistoryKind::Feature,sweep.id);
    auto path=Sketch::from_serialized(sweep.sweep2d.path_sketch);
    path.name="Wire path";
    path.plane=Plane::XY;
    path.plane_auto=false;
    for(const auto& edge:r.at("edges")) {
        if(edge.size()==4)static_cast<void>(path.add_segment(edge[0],edge[1],edge[2],edge[3],1.e-8));
        else static_cast<void>(path.add_arc(edge[4],edge[5],edge[0],edge[1],edge[2],edge[3],false,1.e-8,edge[6]));
    }
    sweep.sweep2d.path_sketch=path.serialized();
    Part::reframe_sweep2d_sketches(sweep);
    const auto station=Part::sweep2d_route(sweep).stations.front();
    const auto i=Part::ensure_sweep2d_profile(sweep,station.point_id,station.incoming);
    auto& source=sweep.sweep2d.profiles[i].sketch_serialized;
    auto section=Sketch::from_serialized(source);
    section.name="Wire section";
    static_cast<void>(section.add_circle(0,0,radius));
    source=section.serialized();
}

void shape(Model& m,const Record& r) {
    if(r.contains("edges"))spring(m,r);
    else if(r.contains("holes"))plate(m,r);
    else if(r.contains("hole"))keeper(m,r);
    else {
        const double R=r.at("radius");
        m.add("Ring",Plane::XY,0);
        static_cast<void>(m.sketch().add_circle(0,R,r.at("wire").get<double>()/2));
        m.axis(0,r.at("arc").get<double>()*180/pi);
    }
}

void series_model(Model& m,const Record& rows,const std::string& prefix) {
    // Reuse the ring-family selection contract. Different sizes have
    // different topology, including the hole patterns of shaft plates.
    auto& ref=m.part.history.emplace_back(Part::create_sketch_container());
    ref.name="Nominal size";
    m.part.insert_history_entry(document::PartHistoryKind::Feature,ref.id);
    auto& s=m.part.sketches.emplace_back();
    s.id=kernel::make_stable_id();
    s.name=ref.name;
    s.owner_container_id=ref.id;
    s.plane=Plane::XY;
    s.plane_auto=false;
    const auto circle=s.add_circle(0,0,rows.front().at("size").get<double>()/2,true);
    s.set_point_fixed(s.circles.front().center_point_id,true);
    auto nominal=s.create_circle_diameter_dimension(circle);
    s.apply_dimension(nominal);
    const auto key=m.symbol(s.id,"dimension:"+nominal.id);
    m.table.columns.push_back(key);
    m.table.bindings[key]={"dimension",s.id,"dimension:"+nominal.id};
    m.program<<"stock = \""<<prefix<<"\" & "<<key<<"\n";
    for(const auto& r:rows) {
        document::FamilyInstance instance;
        instance.name=r.at("name");
        instance.values[key]=value(r.at("size"));
        m.table.instances.push_back(std::move(instance));
    }
    for(std::size_t i=0;i<rows.size();++i) {
        const auto start=m.part.history.size();
        shape(m,rows[i]);
        for(std::size_t j=start;j<m.part.history.size();++j) {
            auto& f=m.part.history[j];
            f.suppressed=i!=0;
            f.name+=" "+value(rows[i].at("size"));
            m.table.columns.push_back(f.name);
            m.table.bindings[f.name]={"feature",f.id,{}};
            for(std::size_t k=0;k<rows.size();++k)
                m.table.instances[k].values[f.name]=i==k?"yes":"no";
        }
    }
}

void verify_result(const Part& p,const std::vector<kernel::BodyResult>& bodies,const Record& r) {
    const double volume=check_mass(p,bodies),expected=r.at("volume");
    const auto box=solid(bodies.back());
    if(std::abs(volume-expected)>std::max(1.e-6,expected*1.e-6))
        throw std::runtime_error("Volume "+value(volume)+" expected "+value(expected));
    require(p.user_parameters.at("stock")==std::string(r.contains("hole")?"t=":"Ø")+value(r.at("size")),"Wrong nominal stock");
    for(int i=0;i<3;++i)require(box[i+3]>box[i],"Degenerate solid");
}

void build_series(const Record& group,const fs::path& out,bool check) {
    const std::string folder=group.at("folder"),standard=group.at("standard");
    const auto& rows=group.at("rows");
    for(std::size_t i=0;i<=rows.size();++i) {
        const bool family=i==rows.size();
        const auto& size=rows[family?0:i];
        const std::string name=size.at("name").get<std::string>()+(family?"-generated":"");
        const auto path=out/folder/(name+".prtz");
        std::cout<<name<<" "<<std::flush;
        if(!check) {
            Model model(name,standard,description(folder));
            const std::string prefix=size.contains("hole")?"t=":"Ø";
            if(family)series_model(model,rows,prefix);
            else {
                shape(model,size);
                model.program<<"stock = \""<<prefix<<size.at("size").get<double>()<<"\"\n";
            }
            model.save(path);
        }
        std::vector<kernel::BodyResult> bodies;
        auto p=Part::load(path,&bodies);
        verify_result(p,bodies,size);
        if(family) {
            const auto table=document::parse_family_table(p.family_table);
            require(table.instances.size()==rows.size(),"Missing Family member");
            for(const auto& r:rows) {
                workspace::Workspace live;
                live.add_part(p);
                const auto code=workspace::open_family_instance(live,engine,p.document_id,r.at("name").get<std::string>(),false);
                const auto& session=live.open_part(code)->session;
                verify_result(session.document(),session.calculated_boundaries(),r);
            }
        }
        std::cout<<"OK"<<std::endl;
    }
}

void catalogue(const fs::path& manifest,const fs::path& out,std::string_view filter,bool verify_only) {
    std::ifstream input(manifest);
    const auto data=Record::parse(input);
    for(const auto& series:data)
        if(filter.empty()||series.at("folder").get<std::string>()==filter)build_series(series,out,verify_only);
}
} // namespace retainers
