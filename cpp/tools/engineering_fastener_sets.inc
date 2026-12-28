// Prepare the factory set interfaces in a staging tree, then read the result
// back through normal Part / Family operations. Never edit an input file here.
namespace fastener_sets {
using Json=nlohmann::json;
using Ref=document::PortReference;
using namespace kernel::sheet_material;
const fs::path root="config/lib/02-ENGINEERING-TABLES/05-FASTENERS";
bool close(double a,double b){return std::abs(a-b)<1.e-6;}

std::array<document::RoutingPort,2> supports(const Part& p,const kernel::ViewerReferenceGeometry& refs,
        const std::string& role,double diameter){
    const bool screw=role=="screw",nut=role=="nut";
    const auto& seat=p.history.at(screw?1:0).id;
    const auto& bore=p.history.at(nut?3:0).id;
    std::array<document::RoutingPort,2> ports{{{1,"A"},{2,"B"}}};
    double radius=std::numeric_limits<double>::infinity();
    for(const auto& face:refs.triangle_references){
        if(!face.surface)continue;
        const auto& s=*face.surface;
        if(!close(std::abs(s.axis.z),1.))continue;
        const Ref ref{"face",face.owner_id,face.semantic_key,{}};
        if(face.owner_id==seat&&s.kind==kernel::SurfaceGeometry::Kind::Plane){
            const auto normal=s.reversed?-s.axis.z:s.axis.z;
            // Under the head, the contact normal points along the shank.
            if(close(s.origin.z,0.)&&normal*(screw?1.:-1.)>0.)ports[0].references[0]=ref;
            if((screw?s.origin.z<-.001:s.origin.z>.001)&&s.origin.z*normal>0.)
                ports[1].references[0]=ref;
        }else if(face.owner_id==bore&&s.kind==kernel::SurfaceGeometry::Kind::Cylinder&&
                close(s.origin.x,0.)&&close(s.origin.y,0.)&&s.radius<radius){
            radius=s.radius;
            for(auto& port:ports)port.references[1]=ref;
        }
    }
    require(screw?close(2*radius,diameter):nut?(radius>0.&&2*radius<diameter):
        (2*radius>diameter&&2*radius<1.4*diameter),"Wrong axial support");
    return ports;
}

void validate(const Json& item,const Part& p,const kernel::ViewerReferenceGeometry& refs){
    const double d=item.at("size");
    const auto role=item.at("role").get<std::string>();
    const auto ports=document::RelationProgram(p.relations).routing_ports();
    require(ports.size()==2&&ports[0].name=="A"&&ports[1].name=="B","Missing axial ports");
    const auto a=workspace::resolve_routing_port(ports[0],refs),b=workspace::resolve_routing_port(ports[1],refs);
    const auto sign=role=="screw"?1.:-1.;
    require(a&&b&&close(a->outward.z,sign)&&close(b->outward.z,-sign)&&
        close(dot(a->point,a->point),0.)&&close(b->point.x,0.)&&close(b->point.y,0.)&&
        -sign*b->point.z>0.,"Wrong bearing planes");
    require(close(std::stod(p.user_parameters.at("SET_SIZE")),d),"Nominal diameter mismatch");
    if(role!="washer")require(close(std::stod(p.user_parameters.at("SET_PITCH")),item.at("pitch")),"Pitch mismatch");
    if(role=="screw")require(close(-b->point.z,item.at("height")),"Head height mismatch");
    if(role=="washer"){
        const auto anchored=workspace::component_set::grip(ports.front(),ports.back().references[0],{},refs);
        const auto other=workspace::component_set::grip(ports.back(),{},b->point.z,refs);
        require(anchored&&other&&anchored->bore&&*anchored->bore>d&&
            close(anchored->length,b->point.z)&&close(other->second.point.z,0.),"Invalid washer grip");
    }
}

void build(const Json& item,const fs::path& out){
    const auto name=item.at("file").get<std::string>();
    auto p=Part::load(root/name);
    const auto role=item.at("role").get<std::string>();
    const double d=item.at("size"),pitch=item.at("pitch");
    const auto id=p.document_id;
    auto table=document::parse_family_table(p.family_table);
    require(table.columns.empty()&&table.instances.empty()&&
        document::RelationProgram(p.relations).routing_ports().empty(),"Unexpected custom Part");
    workspace::Workspace original;
    original.add_part(p);calculate(original,id);
    auto& session=original.open_part(id)->session;
    const auto& bodies=session.calculated_boundaries();
    const auto volume=check_mass(session.document(),bodies);
    auto ports=supports(p,bodies.back().mesh.original_references,role,d);
    p.relations+="\n";
    for(auto& port:ports)p.relations+=document::routing_port_statement(port)+"\n";
    const auto publish=[&](const std::string& key,double value,const std::string& expression){
        heating::parameter(p,key,value);p.relations+=key+" = "+expression+"\n";
    };
    publish("SET_SIZE",d,role=="screw"?"d1":role=="nut"?"d58":heating::value(d));
    if(role!="washer")publish("SET_PITCH",pitch,role=="nut"?"d59":heating::value(pitch));
    if(role=="screw"){
        const auto refs=workspace::family_references(original,id);
        const auto key=std::string("d12");
        const auto ref=std::ranges::find_if(refs,[&](const auto& entry){return entry.name==key;});
        require(ref!=refs.end()&&ref->binding.owner_id==p.history.front().id&&
                ref->binding.semantic_key=="parameter:side0_length","Unsupported screw definition");
        publish("SET_LENGTH",std::stod(ref->value),key);
        int index=0;
        for(const auto& hole:item.at("clearance")){
            const auto nominal=hole.get<double>();
            publish("SET_CLEARANCE_"+std::to_string(++index),nominal,heating::value(nominal));
        }
        table.columns.push_back(key);table.bindings[key]=ref->binding;
        for(const auto& value:item.at("lengths")){
            auto& row=table.instances.emplace_back();
            row.values[key]=std::to_string(value.get<int>());
            row.name="M"+heating::value(d)+"x"+row.values.at(key);
        }
    }
    workspace::Workspace live;
    live.add_part(std::move(p));
    if(!table.columns.empty())static_cast<void>(workspace::set_family_table(live,id,table));
    calculate(live,id);
    auto& product=live.open_part(id)->session;
    const auto& results=product.calculated_boundaries();
    require(close(volume,check_mass(product.document(),results)),"Source volume changed");
    validate(item,product.document(),results.back().mesh.original_references);
    fs::create_directories(out.parent_path());
    require(!fs::exists(out),"Destination exists");
    product.document().save(out,results);
}

void verify(const Json& item,const fs::path& path){
    std::vector<kernel::BodyResult> bodies;
    auto p=Part::load(path,&bodies);
    const auto volume=check_mass(p,bodies);
    validate(item,p,bodies.back().mesh.original_references);
    const auto table=document::parse_family_table(p.family_table);
    require(table.instances.size()==item.at("lengths").size(),"Unexpected length count");
    if(table.instances.empty())return;
    const auto id=p.document_id;
    const auto d=item.at("size").get<double>(),initial=std::stod(p.user_parameters.at("SET_LENGTH"));
    for(std::size_t i=0;i<table.instances.size();++i){
        const auto mm=item.at("lengths").at(i).get<double>();
        workspace::Workspace live;live.add_part(p);
        const auto code=workspace::open_family_instance(live,engine,id,table.instances[i].name,false);
        const auto& instance=live.open_part(code)->session;
        const auto& part=instance.document();
        const auto& actual=instance.calculated_boundaries();
        validate(item,part,actual.back().mesh.original_references);
        const auto expected=volume+std::numbers::pi*d*d*.25*(mm-initial);
        require(close(std::stod(part.user_parameters.at("SET_LENGTH")),mm)&&
            std::abs(check_mass(part,actual)-expected)<1.e-7*expected,"Wrong shank length or volume at "+std::to_string(mm));
    }
}

void run(const fs::path& manifest,const fs::path& stage,bool check){
    std::ifstream input(manifest);const auto items=Json::parse(input);
    int errors=0;
    for(const auto& item:items){
        const auto name=item.at("file").get<std::string>();
        try{
            const fs::path relative(name);
            require(!relative.is_absolute()&&relative.extension()==".prtz"&&name.find("..")==name.npos,"Invalid path");
            const auto file=stage/relative;
            if(!check)build(item,file);
            verify(item,file);
            std::cout<<name<<" "<<item.at("lengths").size()<<" rows passed"<<std::endl;
        }catch(const std::exception& e){++errors;std::cerr<<name<<": "<<e.what()<<std::endl;}
    }
    require(!items.empty()&&!errors,"Fastener set checks failed");
}
} // namespace fastener_sets
