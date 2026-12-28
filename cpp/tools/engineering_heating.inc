// Native parts from tools/heating_families.py. Author in an empty staging directory.
// A separate pass opens the files and evaluates every row using ordinary Family operations.
namespace heating {
using namespace bearings;
using namespace kernel::sheet_material;
using Ref=document::PortReference;
const fs::path library="config/lib/02-ENGINEERING-TABLES";

void parameter(Part& p,const std::string& key,double initial) {
    if(!p.user_parameters.contains(key))p.user_parameter_order.push_back(key);
    p.user_parameter_values[key][""]=p.user_parameters[key]=value(initial);
}

void fitting(Model& m,const Json& def) {
    auto rows=def.at("rows");
    for(auto& row:rows)for(std::size_t i=1;i<row.size();++i)row[i]=value(row[i].get<double>());
    const auto a=inputs(m,rows,Series{"","","",rows[0][0].get<std::string>(),{},0,{}},false);
    auto& p=m.part;
    if(def.at("kind")=="elbow") {
        const auto d=a.at(0),t=a.at(1),r=a.at(2);
        m.add("Elbow",Plane::XY,0);
        circle(m,r,d*.5);
        auto& section=m.sketch();
        const auto inside=section.add_circle(0,r.v,d.v*.5-t.v);
        drive(m,section.create_circle_radius_dimension(inside),d*.5-t);
        m.axis(0,90.);
        m.feature().feature.centroid_centerline=true;
        parameter(p,"TURN",90.);
        m.program<<"input(TURN, angle)\nrequire(TURN > 0 and TURN < 180)\n";
        m.drive("side0_angle","TURN");
        m.program<<"PIPE_OD = "<<d.expr<<"\nPIPE_WALL = "<<t.expr<<"\nBEND_RADIUS = "<<r.expr
                 <<"\nstock = PIPE_OD & \"x\" & PIPE_WALL & \" / R\" & BEND_RADIUS & \" / \" & TURN & \"°\"\n";
        return;
    }
    if(def.at("kind")=="gasket") {
        m.add("Gasket",Plane::XY,0);
        parameter(p,"INSTALLED",2.);
        m.feature().feature.sides[0].length=2.;
        m.program<<"input(INSTALLED, length)\nrequire(INSTALLED > 0)\n";
        m.drive("side0_length","INSTALLED");
        sections::bore(m,a[2]);sections::bore(m,a[3]);
        m.program<<"PIPE_OD = "<<a[1].expr<<"\nstock = \"DN \" & "<<a[0].expr<<" & \" PN 16 / \" & INSTALLED\n";
        return;
    }
    const auto d=a[2],bore=a[3],b=a[4],pitch=a[5],face=a[6],f=a[7],hole=a[8];
    const int count=def.at("holes");
    m.add("Flange plate",Plane::XY,0);
    auto plate=b-f;
    m.feature().feature.sides[0].length=plate.v;
    m.drive("side0_length",plate.expr);
    sections::bore(m,d);sections::bore(m,bore);
    for(int i=0;i<count;++i) {
        const double angle=2*std::numbers::pi*i/count;
        auto& s=m.sketch();
        const auto projection=[&](double factor){return std::abs(factor)<1.e-12?Dim(0.):pitch*(factor*.5);};
        const auto x=projection(std::cos(angle)),y=projection(std::sin(angle));
        const auto circleId=s.add_circle(x.v,y.v,hole.v*.5);
        const auto center=s.circles.back().center_point_id;
        coordinate(m,center,"sketch_axis:y",x);coordinate(m,center,"sketch_axis:x",y);
        drive(m,s.create_circle_diameter_dimension(circleId),hole);
    }
    // b includes f. Both profiles start at the back datum. Their union has
    // one continuous bore, and moving the face never changes the bolt circle.
    m.add("Raised face",Plane::XY,0);
    m.feature().feature.sides[0].length=b.v;
    m.drive("side0_length",b.expr);
    sections::bore(m,face);sections::bore(m,bore);
    m.program<<"PIPE_OD = "<<a[1].expr<<"\nFLANGE_BORE = "<<bore.expr
             <<"\nstock = \"DN \" & "<<a[0].expr<<" & \" PN 16 / "<<count<<"x\" & "<<hole.expr<<"\n";
}

void stock_family(Model& m,const Json& def,const fs::path& file) {
    const bool head=def.at("kind")=="head";
    const bool added=!head&&file.parent_path().filename()=="05-OTHER";
    const auto source=head?file.parent_path()/def.at("source").get<std::string>():
        added?file.parent_path().parent_path()/"02-SEAMLESS/PT-EN10216-1-generated.prtz":file;
    auto& p=m.part;
    p=Part::load(library/source);
    if(added||head) {
        p=Part::from_serialized(p.serialized({},{kernel::make_stable_id(),{},file}));
        p.name=file.stem().string();
        p.user_parameter_values["standard"][""]=p.user_parameters["standard"]=def.at("standard").get<std::string>();
        if(added) {
            p.user_parameters["name"]=p.user_parameters.at("standard");
            p.user_parameter_values["name"]={{"",p.user_parameters.at("name")}};
        }
    }
    auto& table=m.table;

    if(head) {
        const auto& s=p.sketches.at(0);
        for(int i:{1,2,3,4,5}) {
            const auto key="dimension:"+s.dimensions.at(i).id;
            const auto symbol=m.symbol(s.id,key);
            table.columns.push_back(symbol);table.bindings[symbol]={"dimension",s.id,key};
        }
        m.program<<"PIPE_OD = 2 * "<<table.columns[0]<<"\nPIPE_WALL = "<<table.columns[1]
                 <<"\nstock = PIPE_OD & \"x\" & PIPE_WALL\n";
    } else {
        table=document::parse_family_table(p.family_table);
        require(table.columns.size()==2&&table.columns[0]=="d1"&&table.columns[1]=="d9","Changed tube driver");
        m.program<<"d10 = d1\nd30 = (d1 - (2 * d9))\nL = d18 + d19\n"
                 <<"PIPE_OD = d1\nPIPE_WALL = d9\nstock = \"Ø\" & d1 & \"x\" & d9 & \"x\" & L\n";
    }
    auto original=std::move(table.instances);table.instances.clear();
    for(const auto& item:def.at("rows")) {
        const auto name=item.at(0).get<std::string>();
        const auto old=std::ranges::find(original,name,&document::FamilyInstance::name);
        auto& row=table.instances.emplace_back();row.name=name;
        if(!added&&old!=original.end())row=*old;
        for(std::size_t i=0;i<table.columns.size();++i) {
            const auto number=item[i+1].get<double>()/(head&&i==0?2.:1.);
            row.values[table.columns[i]]=value(number);
        }
    }
    if(added) {
        const auto title=p.user_parameters.at("name");
        workspace::apply_family_variant(p,table,table.instances.front());
        p.name=file.stem().string();
        p.user_parameters["name"]=title;p.user_parameter_values["name"]={{"",title}};
    }
}

std::vector<document::RoutingPort> interfaces(const kernel::ViewerReferenceGeometry& refs,
        const Json& def,const Json& row) {
    const auto kind=def.at("kind").get<std::string>();
    const bool flange=kind=="flange"||kind=="gasket",elbow=kind=="elbow",head=kind=="head";
    const double bore=flange?row.at(4).get<double>()*.5:row[1].get<double>()*.5-row[2].get<double>();
    const auto near=[](double a,double b){return std::abs(a-b)<1.e-6;};
    std::vector<document::RoutingPort> ports{{1,"A"},{2,"B"}};
    if(head)ports.resize(1);
    std::set<std::string> seen;
    double left=1e10,right=-1e10;
    for(const auto& face:refs.triangle_references)if(face.surface&&seen.insert(face.owner_id+face.semantic_key).second) {
        const auto& s=*face.surface;
        Ref ref{"face",face.owner_id,face.semantic_key,{}};
        if(s.kind==kernel::SurfaceGeometry::Kind::Plane) {
            const auto n=mul(unit(s.axis),s.reversed?-1.:1.);
            if(head&&!face.semantic_key.starts_with("generated:"))continue;
            if(kind=="flange"&&!near(s.origin.z,0)&&!near(s.origin.z,row[5]))continue;
            const bool first=head||(elbow?near(s.origin.z,0):flange?near(s.origin.z,0):n.x<0);
            if((flange||elbow)&&first&&n.z>0)continue;
            if(kind=="tube") {
                if(first){if(s.origin.x>=left)continue;left=s.origin.x;}
                else {if(s.origin.x<=right)continue;right=s.origin.x;}
            }
            ports[first?0:1].references[0]=ref;
        } else if(s.kind==kernel::SurfaceGeometry::Kind::Cylinder) {
            if(near(s.radius,bore))for(auto& port:ports)port.references[1]=ref;
            if(kind=="flange"&&near(s.origin.x,row[6].get<double>()*.5)&&near(s.origin.y,0))
                for(auto& port:ports)port.references[2]=ref;
        }
    }
    if(elbow)for(const auto& axis:refs.axes) {
        const auto& r=axis.reference;
        if(r.semantic_key.starts_with("axis:section:"))
            ports[near(axis.point.z,0)?0:1].references[1]={"axis",r.owner_id,r.semantic_key,{}};
    }
    for(const auto& port:ports)
        require(workspace::resolve_routing_port(port,refs).has_value()&&(kind!="flange"||!port.references[2].kind.empty()),
            "Missing fitting support "+port.name+" "+port.references[0].semantic_key.substr(0,8)+" / "+port.references[1].semantic_key.substr(0,12));
    return ports;
}
void author(const Json& def,const fs::path& file,const fs::path& out) {
    Model m(file.stem().string(),def.at("standard"),def.contains("names")?def.at("names").get<Names>():Names{{"en","Tube"}});
    if(def.at("kind")=="tube"||def.at("kind")=="head")stock_family(m,def,file);
    else fitting(m,def);
    auto& p=m.part;
    p.physical_parameters["MATERIAL_NAME"]=def.at("material").get<std::string>();
    p.physical_parameters["MASS_DENSITY"]=def.at("kind")=="gasket"?"0.00000130":"0.00000785";
    p.physical_parameter_units["MASS_DENSITY"]="kg/mm^3";
    parameter(p,"PIPE_OD",1.);
    if(def.at("kind")!="flange"&&def.at("kind")!="gasket")parameter(p,"PIPE_WALL",1.);
    if(def.at("kind")=="elbow")parameter(p,"BEND_RADIUS",1.);
    if(def.at("kind")=="flange")parameter(p,"FLANGE_BORE",1.);
    m.program<<"material = material.name\n";
    p.relations=m.program.str();
    workspace::Workspace live;
    const auto id=p.document_id;
    live.add_part(p);calculate(live,id);
    const auto& session=live.open_part(id)->session;
    const auto& refs=session.calculated_boundaries().back().mesh.original_references;
    auto row=def.at("rows").front();
    if(def.at("kind")=="tube"||def.at("kind")=="head"){
        const auto& properties=session.document().user_parameters;
        row[1]=std::stod(properties.at("PIPE_OD"));row[2]=std::stod(properties.at("PIPE_WALL"));
    }
    for(const auto& port:interfaces(refs,def,row))
        m.program<<document::routing_port_statement(port)<<"\n";
    m.save(out);
}

void verify(const Json& def,const fs::path& file) {
    std::vector<kernel::BodyResult> bodies;
    auto part=Part::load(file,&bodies);
    check_mass(part,bodies);
    const auto id=part.document_id;
    workspace::Workspace live;
    live.add_part(part);
    calculate(live,id);
    const auto table=document::parse_family_table(part.family_table);
    require(table.instances.size()==def.at("rows").size(),"Family row count");
    const auto k=def.at("kind").get<std::string>();
    for(const auto& row:def.at("rows")) {
        const auto name=row[0].get<std::string>();
        try {
            const auto code=workspace::open_family_instance(live,engine,id,name,false);
            const auto& session=live.open_part(code)->session;
            const auto& p=session.document();
            const auto& results=session.calculated_boundaries();
            const auto v=check_mass(p,results);
            const auto& refs=results.back().mesh.original_references;
            const auto n=[&](int i){return row[i].get<double>();};
            const double pi=std::numbers::pi;
            const auto near=[](double a,double b){return std::abs(a-b)<1.e-6;};
            const auto properties=p.user_parameters;
            require(near(std::stod(properties.at("PIPE_OD")),n(k=="flange"||k=="gasket"?2:1))&&
                properties.at("material")==def.at("material").get<std::string>()&&
                std::abs(std::stod(p.physical_parameters.at("MASS_DENSITY"))-(k=="gasket"?1300.e-9:7850.e-9))<1.e-13,"Invalid stock properties");
            double expected=0;
            if(k=="flange") {
                expected=pi*.25*((n(3)*n(3)-n(4)*n(4)-def.at("holes").get<int>()*n(9)*n(9))*(n(5)-n(8))
                    +(n(7)*n(7)-n(4)*n(4))*n(8));
            } else if(k=="gasket")expected=pi*.5*(n(3)*n(3)-n(4)*n(4));
            else if(k=="head")expected=n(6);
            else expected=pi*n(2)*(n(1)-n(2))*(k=="tube"?200.:pi*.5*n(3));
            require(std::abs(v-expected)<1.e-7*expected,"Volume "+value(v)+" expected "+value(expected));
            const auto ports=document::RelationProgram(p.relations).routing_ports();
            require(ports.size()==(k=="head"?1:2),"Wrong port count");
            std::vector<workspace::PortFrame> frames;
            for(const auto& port:ports) {
                const auto f=workspace::resolve_routing_port(port,refs);
                require(f.has_value(),"Unresolved port "+port.name);
                frames.push_back(*f);
            }
            const auto& a=frames.front();const auto& b=frames.back();
            if(k=="head")require(near(dot(a.point,a.point),0),"Wrong head seat");
            else {
                const auto diff=sub(b.point,a.point);
                const auto span=k=="tube"?200.:k=="elbow"?std::sqrt(2.)*n(3):k=="gasket"?2.:n(5);
                require(near(std::sqrt(dot(diff,diff)),span)&&near(dot(a.outward,b.outward),k=="elbow"?0.:-1.)&&
                    dot(diff,b.outward)>0&&dot(diff,a.outward)<0,"Port spacing or normals");
                if(k=="flange")require(a.clocking&&b.clocking&&near(a.clocking->x,1.)&&near(b.clocking->x,1.),"Wrong bolt orientation");
            }
        } catch(const std::exception& e){throw std::runtime_error(name+": "+e.what());}
    }
}
void run(const fs::path& manifest,const fs::path& root,bool check,const std::string& only) {
    std::ifstream input(manifest);
    const auto list=Json::parse(input);
    int total=0,errors=0;
    for(const auto& [relative,def]:list.items()) {
        if(!only.empty()&&relative.find(only)==std::string::npos)continue;
        std::cerr<<relative<<std::endl;
        try {
            if(!check)author(def,relative,root/relative);
            verify(def,root/relative);
            total+=int(def.at("rows").size());
        } catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<std::endl;++errors;}
    }
    std::cout<<total<<" heating variants verified, "<<errors<<" errors\n";
    require(total>0&&errors==0,"Heating catalogue incomplete");
}
} // namespace heating
