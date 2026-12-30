// Native factory Parts. Each row owns an ordinary Family definition.
namespace retainers {
using Sketch=sketcher::Sketch;
using Plane=sketcher::SketchPlane;
using Feature=document::HistoryContainer;
using Operation=document::FeatureSideOperation;
using Names=std::map<std::string,std::string>;

Names labels(std::array<std::string,7> names) {
    constexpr std::array languages{"cs","en","de","fr","ru","it","pl"};
    Names result;
    for(std::size_t i=0;i<languages.size();++i)result.emplace(languages[i],names[i]);
    return result;
}

struct Model {
    Part part;
    document::FamilyTable table;
    std::ostringstream program;

    Model(const std::string& code,const std::string& standard,const Names& description) :
        part(Part::load("config/templates/START_PART_mm.prtz")) {
        part.document_id=kernel::make_stable_id();
        part.name=code;
        const auto body=part.body_history.create_body("Body 1");
        part.body_history.activate(body);
        part.document_precision["decimal_places"]="9";
        const auto pin=Part::load("config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/03-DOWELS/02-SOFT/DP-ISO2338-D08.0-generated.prtz");
        part.user_parameter_labels=pin.user_parameter_labels;
        part.user_parameter_values["name"]=description;
        part.user_parameters["name"]=description.at("en");
        part.user_parameter_values["standard"]={{"",standard}};
        part.user_parameters["standard"]=standard;
        part.user_parameter_values["quantity"]={{"","-"}};
        part.user_parameters["quantity"]="-";
        program.precision(16);
        program<<"mass = model.mass\n";
    }

    Feature& add(std::string name,Plane plane,double offset) {
        auto& s=part.sketches.emplace_back();
        s.id=kernel::make_stable_id();
        s.name=name+" - 2D";
        s.plane=plane;
        s.plane_auto=false;
        s.plane_offset=offset;
        auto& f=part.history.emplace_back(Part::create_feature_container(s.id));
        f.name=std::move(name);
        f.feature.profile_plane_offset=offset;
        s.owner_container_id=f.id;
        part.insert_history_entry(document::PartHistoryKind::Feature,f.id);
        return f;
    }
    Sketch& sketch(){return part.sketches.back();}
    Feature& feature(){return part.history.back();}
    std::string symbol(const std::string& owner,const std::string& key) {
        part.synchronize_dimension_identifiers();
        const auto result=part.dimension_identifiers.identifier(owner,key);
        require(!result.empty(),"Unknown dimension "+key);
        return result;
    }
    std::string dim(const std::string& key) {
        return symbol(feature().id,"parameter:"+key);
    }
    void drive(const std::string& key,const std::string& expression) {
        program<<dim(key)<<" = "<<expression<<"\n";
    }
    void axis(double y,double angle,bool reverse=false) {
        const auto line=sketch().add_segment(-6,y,6,y,1.e-8,true);
        sketch().set_segment_centerline(line,true);
        auto& f=feature().feature;
        f.axis_segment_id=line;
        f.sides[0].operation=Operation::Revolution;
        f.sides[0].angle_degrees=angle;
        f.reversed_sides=reverse;
    }
    void state(bool active) {
        auto& f=feature();
        f.suppressed=!active;
        table.columns.push_back(f.name);
        table.bindings[f.name]={"feature",f.id,{}};
        for(std::size_t i=0;i<table.instances.size();++i)
            table.instances[i].values[f.name]=((i%2==0)==active)?"yes":"no";
    }
    void save(const fs::path& out) {
        require(!fs::exists(out),"Use a fresh staging directory");
        part.relations=program.str();
        const auto id=part.document_id;
        workspace::Workspace live;
        live.add_part(std::move(part));
        if(!table.instances.empty())static_cast<void>(workspace::set_family_table(live,id,table));
        calculate(live,id);
        auto& session=live.open_part(id)->session;
        static_cast<void>(check_mass(session.document(),session.calculated_boundaries()));
        fs::create_directories(out.parent_path());
        session.document().save(out,session.calculated_boundaries());
    }
};

void half_disk(Sketch& s,double y,double radius,bool upper) {
    static_cast<void>(s.add_segment(-radius,y,radius,y));
    static_cast<void>(s.add_arc(0,y,radius,y,-radius,y,false,1.e-8,!upper));
}

std::array<double,6> solid(const kernel::BodyResult& packet,int count=1) {
    require(packet.body_outputs.size()==1,"Expected one Body");
    const auto& output=packet.body_outputs.begin()->second.get();
    TopoDS_Shape shape;
    BRep_Builder builder;
    std::istringstream input(output.kernel_shape.get());
    BRepTools::Read(shape,input,builder);
    require(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid BRep");
    int n=0;
    for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++n;
    require(n==count,"Unexpected solid count "+std::to_string(n));
    Bnd_Box box;
    BRepBndLib::AddOptimal(shape,box,false,false);
    std::array<double,6> bounds;
    box.Get(bounds[0],bounds[1],bounds[2],bounds[3],bounds[4],bounds[5]);
    return bounds;
}

// Pin axis Z, shaft axis X. The gap separates the flat faces in the hole.
// The catalogue length starts at the eye neck and ends at the shorter tip.
const double pi=std::acos(-1.);

std::string value(double n) {
    std::ostringstream stream;
    stream.precision(15);
    stream<<n;
    return stream.str();
}

std::string padded(int size,int digits) {
    auto text=std::to_string(size);
    require(text.size()<=std::size_t(digits),"Dimension exceeds filename width");
    return std::string(digits-text.size(),'0')+text;
}

struct Split {
    double nominal,diameter,head,extension;
    std::vector<int> lengths;
    double gap=diameter/70, wire=(diameter-gap)/2;
    double bend=wire*25/23, shift=bend+gap/2;
    double eye=diameter-wire,rise=head-diameter;
    double neck=(rise*rise-eye*eye+gap*gap/4)/(2*eye-gap);
    double alpha=std::atan2(rise,neck+gap/2);
    double centroid=4*wire/(3*pi);

    // Per-length initial assembly diameter, independent of the product size.
    static double shaft(double length){return std::round(length*6.25)/10;}
    std::string stock(int length)const{return value(nominal)+"x"+value(length);}
    std::string file(int length)const{
        int d10=std::lround(10*nominal);
        return "SP-ISO1234-D"+padded(d10/10,2)+"."+value(d10%10)+"x"+padded(length,3);
    }

void build(const fs::path& out,int size,bool family) const {
    const double h=shaft(size)/2;
    Model m(out.stem().string(),"ISO 1234",labels({"Závlačka","Split pin","Splint","Goupille fendue","Шплинт","Copiglia","Zawleczka"}));
    if(family)for(int length:lengths) {
        const auto label=stock(length);
        const auto key="ISO1234-"+label;
        m.table.instances.push_back({key+"-B",{}, {},false,labels({"Ohnutá","Bent","Gebogen","Pliée","Разогнутый","Piegata","Rozgięta"})});
        m.table.instances.push_back({key+"-S",{}, {},false,labels({"Rovná","Straight","Gerade","Droite","Прямой","Diritta","Prosta"})});
        for(auto i=m.table.instances.size()-2;i<m.table.instances.size();++i)
            for(auto& [lang,text]:m.table.instances[i].labels)text=label+" - "+text;
    }
    auto& guide=m.part.history.emplace_back(Part::create_sketch_container());
    guide.name="ØD";
    m.part.insert_history_entry(document::PartHistoryKind::Feature,guide.id);
    auto& section=m.part.sketches.emplace_back();
    section.id=kernel::make_stable_id();
    section.name=guide.name;
    section.owner_container_id=guide.id;
    section.plane=Plane::YZ;
    section.plane_auto=false;
    const auto circle=section.add_circle(0,0,h,true);
    section.set_point_fixed(section.circles.back().center_point_id,true);
    auto diameter=section.create_circle_diameter_dimension(circle);
    section.apply_dimension(diameter);
    const auto diameter_id=m.symbol(section.id,"dimension:"+diameter.id);
    const auto diameter_binding=document::FamilyColumn{"dimension",section.id,"dimension:"+diameter.id};
    auto& shank=m.add("D / 2",Plane::XY,0);
    shank.feature.symmetric=true;
    shank.feature.sides[0].length=h;
    for(int dir:{1,-1})half_disk(m.sketch(),dir*gap/2,wire,dir>0);
    const auto half=m.dim("side0_length");
    m.drive("side0_length",diameter_id+" / 2");
    shank.suppressed=!family;
    if(family)m.state(true);
    // The short straight leg is the actual L dimension. No construction
    // segment is needed in the shaft section. The wrapped state uses D/2.
    auto& straight=m.add("Short leg L",Plane::XY,-h);
    half_disk(m.sketch(),-gap/2,wire,false);
    straight.feature.sides[0].length=size;
    const auto length_id=m.dim("side0_length");
    m.drive("profile_offset","-"+half);
    if(family) {
        m.table.columns.insert(m.table.columns.begin(),{length_id,diameter_id});
        m.table.bindings[length_id]={"dimension",straight.id,"parameter:side0_length"};
        m.table.bindings[diameter_id]=diameter_binding;
        for(std::size_t i=0;i<m.table.instances.size();++i) {
            const int length=lengths[i/2];
            auto& row=m.table.instances[i];
            row.values[length_id]=value(length);
            row.values[diameter_id]=value(shaft(length));
        }
        m.state(false);
    }
    auto& longer=m.add("Long leg",Plane::XY,-h);
    half_disk(m.sketch(),gap/2,wire,true);
    longer.feature.sides[0].length=size+extension;
    m.drive("profile_offset","-"+half);
    m.drive("side0_length",length_id+" + "+value(extension));
    if(family)m.state(false);
    m.program<<"stock = \""<<nominal<<"x\" & "<<length_id<<"\n";
    // Both ends must clear the eye. The reverse side must reach the fixed
    // tangent section before the short tip. These are geometric limits.
    if(family) {
        m.program<<"require("<<length_id<<" >= "<<lengths.front()<<")\n"
                 <<"require("<<diameter_id<<" >= 0.48 * "<<length_id<<")\n"
                 <<"require("<<diameter_id<<" >= 0.43 * ("<<length_id<<" + "<<extension<<"))\n"
                 <<"require("<<diameter_id<<" >= "<<5*shift<<")\n"
                 <<"require("<<diameter_id<<" <= 0.77 * "<<length_id<<")\n";
    }
    // External tangency of two arcs on either side of the eye.
    for(int dir:{1,-1}) {
        m.add(dir>0?"E1":"E2",Plane::XY,-h);
        half_disk(m.sketch(),dir*gap/2,wire,dir>0);
        m.axis(dir*(neck+gap/2),alpha*180/pi,true);
        m.drive("profile_offset","-"+half);
    }
    for(int dir:{1,-1}) {
        m.add(dir>0?"E3":"E4",Plane::XY,-h-rise);
        half_disk(m.sketch(),dir*eye,wire,dir>0);
        m.axis(0,alpha*180/pi,false);
        if(dir>0) {
            auto& opposite=m.feature().feature.sides[1];
            opposite.operation=Operation::Revolution;
            opposite.angle_degrees=180;
        }
        m.drive("profile_offset","-"+half+" - "+value(rise));
    }
    if(family)for(int dir:{1,-1}) {
        const double length=size+(dir>0?extension:0);
        const auto free=length_id+(dir>0?" + "+value(extension):"")+" - 2 * "+half;
        m.add(dir>0?"B1":"B2",Plane::XY,h);
        half_disk(m.sketch(),dir*gap/2,wire,dir>0);
        // A tight lead-out is internally tangent to the circular wrap.
        const double phi=std::atan2(shift,h);
        const auto tilt="atan2("+value(shift)+", "+half+")";
        m.axis(dir*(bend+gap/2),90+phi*180/pi,false);
        const auto lead=m.dim("side0_angle");
        m.drive("side0_angle","acos(0) + "+tilt);
        m.drive("profile_offset",half);
        m.state(true);
        const auto radius=h/std::cos(phi)+bend;
        auto& tail=m.add(dir>0?"T1":"T2",Plane::XZ,0);
        tail.placement.rotation_x=tail.placement.absolute_rotation_x=-dir*22.5;
        auto& s=m.sketch();
        half_disk(s,-radius,wire,true);
        const auto arc=s.arcs.front();
        const auto segment=s.segments.front().id;
        static_cast<void>(s.add_point_on_line_constraint(arc.center_point_id,"sketch_axis:y"));
        static_cast<void>(s.add_segment_constraint(segment,sketcher::ConstraintKind::Horizontal));
        static_cast<void>(s.add_midpoint_constraint(arc.center_point_id,segment));
        s.apply_dimension(s.create_arc_radius_dimension(arc.id));
        auto height=s.create_axis_dimension(arc.center_point_id,"sketch_axis:x");
        s.apply_dimension(height);
        const auto radial=m.symbol(s.id,"dimension:"+height.id);
        const auto r=m.symbol(s.id,"dimension:"+s.dimensions.front().id);
        const auto sweep=(length-2*h-(pi/2+phi)*(bend-centroid))/(radius-centroid);
        // A fixed section strictly inside every supported wrap avoids moving
        // the attachment. Drive the two revolution limits independently.
        auto& back=tail.feature.sides[1];
        back.operation=Operation::Revolution;
        back.angle_degrees=22.5-phi*180/pi;
        m.axis(0,sweep*180/pi-back.angle_degrees,dir<0);
        const auto backward=m.dim("side1_angle");
        m.drive("side1_angle","acos(-1) * (22.5 / 180) - "+tilt);
        m.program<<radial<<" = "<<half<<" / cos("<<tilt<<") + "<<bend<<"\n";
        // Preserve the developed length at the centroid of each half-disk.
        m.program<<m.dim("side0_angle")<<" = ("<<free<<" - "<<lead<<" / acos(-1) * pi * "<<r
                 <<" * (25 / 23 - 4 / (3 * pi))) / ("<<radial<<" - 4 * "<<r
                 <<" / (3 * pi)) * acos(-1) / pi - "<<backward<<"\n";
        m.state(true);
    }
    m.save(out);
}

void verify(const fs::path& file,int initial,bool family) const {
    std::vector<kernel::BodyResult> bodies;
    auto part=Part::load(file,&bodies);
    const auto area=pi*wire*wire/2;
    const auto loop=2*alpha*(neck-centroid)+(pi+2*alpha)*(eye+centroid);
    const auto expected=area*(2*initial+extension+loop);
    require(pin_families::close(expected,check_mass(part,bodies)),"Generic volume changed");
    solid(bodies.back());
    require(part.user_parameters.at("stock")==stock(initial),"Invalid initial stock");
    require(part.sketches.front().segments.empty()&&part.sketches.front().dimensions.size()==1,
        "Expected only the shaft circle");
    if(!family) {
        const auto bounds=solid(bodies.back());
        require(std::abs(bounds[5]-bounds[2]-head-initial-extension)<2e-6,
                "Invalid straight length");
        return;
    }
    const auto id=part.document_id;
    const auto table=document::parse_family_table(part.family_table);
    require(table.instances.size()==2*lengths.size(),"Missing split pin state");
    for(std::size_t i=0;i<table.instances.size();++i)try {
        const auto& row=table.instances[i];
        const int size=lengths[i/2];
        const double half=shaft(size)/2;
        workspace::Workspace live;
        live.add_part(part);
        const auto code=workspace::open_family_instance(live,engine,id,row.name,false);
        const auto& session=live.open_part(code)->session;
        const double volume=check_mass(session.document(),session.calculated_boundaries());
        const auto& member=session.document();
        const auto& guide=member.sketches.front();
        require(guide.plane==Plane::YZ&&std::abs(guide.circles.front().radius-half)<1.e-7,"Invalid shaft");
        require(pin_families::close(member.history.at(1).feature.sides[0].length,half),"Wrong shaft diameter");
        require(member.user_parameters.at("stock")==stock(size)&&member.user_parameters.at("standard")=="ISO 1234",
            "Wrong split pin stock or standard");
        const auto box=solid(session.calculated_boundaries().back());
        const auto folded=row.name.ends_with("-B");
        require(folded==(i%2==0),"State order changed");
        const auto distance=std::hypot(half,bend+gap/2);
        const auto outer=distance+bend;
        const auto phi=std::asin((bend+gap/2)/distance);
        const auto runout=(pi/2+phi)*(bend-centroid);
        const auto width=[&](double excess) {
            const auto theta=phi+(size+excess-2*half-runout)/(outer-centroid);
            require(theta>phi&&theta<pi,"Invalid wrap angle");
            return std::max(eye+wire,outer*std::sin(std::min(theta,pi/2)));
        };
        const auto near=[](double a,double b){return std::abs(a-b)<2e-6;};
        if(folded)require(outer-wire>half&&outer-wire-half<.2*diameter,"Invalid shaft clearance");
        require(near(box[0],-wire)&&near(box[3],wire)&&near(box[2],-half-head)
                &&near(box[5],folded?half+bend:size+extension-half)
                &&near(box[1],folded?-width(0):-eye-wire)
                &&near(box[4],folded?width(extension):eye+wire),
            "Incorrect eye or leg extent");
        require(pin_families::close(volume,area*(2*size+extension+loop)),"Split pin volume changed");
    }catch(const std::exception& e){throw std::runtime_error(table.instances[i].name+": "+e.what());}
}
};

void split_series(const fs::path& dir,std::string_view selection,bool verify_only) {
    std::ifstream input("tools/data/split-pins.json");
    const auto data=nlohmann::json::parse(input);
    for(const auto& item:data.at("sizes")) {
        const Split pin{item.at("nominal"),item.at("diameter"),item.at("head"),
            item.at("excess"),item.at("lengths").get<std::vector<int>>()};
        if(!selection.empty()&&selection!=value(pin.nominal))continue;
        const auto save=[&](int size,bool family) {
            auto out=dir/(pin.file(size)+(family?"-generated.prtz":".prtz"));
            std::cout<<out.filename().string()<<" "<<std::flush;
            if(!verify_only)pin.build(out,size,family);
            pin.verify(out,size,family);
            std::cout<<"OK"<<std::endl;
        };
        save(item.at("default"),true);
        for(int size:pin.lengths)save(size,false);
    }
}
// Simplified two-solid assembly envelope. The shank is along +Y and the
// round wire pivots about Z inside a clearance bore in the head.
struct Linch {
    int nominal;
    double shaft,length,depth,width;
};
constexpr Linch sizes[]{{6,5.5,42,14,9},{8,7.5,42,15,9},{10,9.5,45,15,12},{12,11,45,15,14}};

// Installed wire. Resolve the vector between the two seats into pitch
// and radius change. Both configurations have the same endpoints and
// nominal winding radius, even though their helix axes are different.
constexpr double mean_radius=23.60,wire_radius=1.8,bore_radius=2.90;
constexpr double dx=4.8,dy=-3.9;
double linch_spring(Model& m,bool locked,double t) {
    auto& spring=m.part.history.emplace_back(Part::create_helical_sweep_container());
    spring.name=locked?"C":"O";
    m.part.insert_history_entry(document::PartHistoryKind::Feature,spring.id);
    const double pitch=dx*std::cos(t)-dy*std::sin(t);
    const double dr=-dx*std::sin(t)-dy*std::cos(t);
    const double r=mean_radius-dr/2;
    auto& placement=spring.placement;
    placement.x=-dx/2;placement.y=-dy/2;
    placement.rotation_z=placement.absolute_rotation_z=-t*180/pi;
    auto& h=spring.helical;
    h.pitch=pitch;
    auto base=Sketch::from_serialized(h.sketches[0]);
    base.name="Coil base";
    base.plane=Plane::YZ;
    base.refresh_default_frame();
    h.circle_id=base.add_circle(r,0,r);
    h.start_point_id=base.add_point(0,0);
    h.sketches[0]=base.serialized();
    auto guide=Sketch::from_serialized(h.sketches[1]);
    guide.name="Seat offset";
    static_cast<void>(guide.add_segment(0,0,dr,pitch));
    h.sketches[1]=guide.serialized();
    auto section=Sketch::from_serialized(h.sketches[2]);
    section.name="Wire";
    static_cast<void>(section.add_circle(0,0,wire_radius));
    h.sketches[2]=section.serialized();
    spring.sweep_precision.custom_tolerance=.0001;
    Part::reframe_helical_sketches(spring);
    m.state(locked);
    const double span2=dx*dx+dy*dy;
    const auto integral=[&](double radius){
        const auto w=2*pi*radius;
        return (w*std::sqrt(span2+w*w)+span2*std::asinh(w/std::sqrt(span2)))/(4*pi);
    };
    return (integral(r+dr)-integral(r))/dr;
}

const fs::path linch_root="config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/02-RETAINERS/11-LINCHPIN";

void linch(const fs::path& out,const Linch& p) {
    Model m(out.stem().string(),"DIN 11023",labels({"Zákolník","Linch pin","Klappstecker","Goupille à anneau",
        "Стопорный палец с кольцом","Spina a scatto","Przetyczka z pierścieniem"}));
    const auto code=std::to_string(p.nominal)+"x"+std::to_string(int(p.length));
    const double height=14,a=p.depth/2,h=height/2,clip=4;
    const double closed=std::asin((p.shaft/2+wire_radius+.045)/(2*mean_radius));
    const auto file=linch_root/out.filename();
    if(fs::exists(file)) {
        m.part=Part::load(file);
        m.table.instances=document::parse_family_table(m.part.family_table).instances;
        for(auto& row:m.table.instances)row.values.clear();
        m.part.family_table=document::serialize_family_table({});
        while(m.part.history.size()>2) {
            const auto key=m.part.history.back().id;
            m.part.erase_history_object(key);
        }
        require(m.part.history.at(0).name=="L"&&m.part.history.at(1).name=="H","Unknown head");
        auto& s=m.sketch();
        s.segments.clear();s.points.clear();s.circles.clear();
    } else {
        m.table.instances={
            {code+"-C",{}, {},false,labels({"Zavřený","Closed","Geschlossen","Fermée","Закрыт","Chiusa","Zamknięta"})},
            {code+"-O",{}, {},false,labels({"Otevřený","Open","Geöffnet","Ouverte","Открыт","Aperta","Otwarta"})}};
        auto& shaft=m.add("L",Plane::XZ,h);
        static_cast<void>(m.sketch().add_circle(0,0,p.shaft/2));
        shaft.feature.sides[0].length=p.length;
        auto& head=m.add("H",Plane::XY,0);
        head.feature.symmetric=true;
        head.feature.sides[0].length=p.width/2;
    }
    const auto length=m.symbol(m.part.history.front().id,"parameter:side0_length");
    m.program<<"stock = \""<<p.nominal<<"x\" & "<<length<<"\n";
    auto& s=m.sketch();
    static_cast<void>(s.add_segment(-a+clip,-h,a,-h));
    static_cast<void>(s.add_segment(a,-h,a,h));
    static_cast<void>(s.add_segment(a,h,-a,h));
    static_cast<void>(s.add_segment(-a,h,-a,-h+clip));
    static_cast<void>(s.add_segment(-a,-h+clip,-a+clip,-h));
    const double depth=p.width/2+.5;
    require(2*bore_radius<std::hypot(dx,dy)&&depth<p.width,"Intersecting seats");
    for(int dir:{-1,1}) {
        auto& cut=m.add(dir<0?"Blind seat 1":"Blind seat 2",Plane::XY,dir*p.width/2);
        cut.combine_mode=document::CombineMode::Subtract;
        cut.feature.sides[0].length=depth;
        cut.feature.reversed_sides=dir>0;
        static_cast<void>(m.sketch().add_circle(dir*dx/2+.48,dir*dy/2+.44,bore_radius));
    }
    const double open=100*pi/180;
    const auto wc=linch_spring(m,true,closed),wo=linch_spring(m,false,open);
    m.save(out);
    auto part=Part::load(out);
    const auto id=part.document_id;
    const auto table=document::parse_family_table(part.family_table);
    const double metal=pi*p.shaft*p.shaft/4*p.length+(height*p.depth-clip*clip/2)*p.width
        -2*pi*bore_radius*bore_radius*depth;
    require(table.instances.size()==2,"Wrong linch pin state count");
    for(const auto& row:table.instances) {
        workspace::Workspace live;
        live.add_part(part);
        const auto instance=workspace::open_family_instance(live,engine,id,row.name,false);
        const auto& session=live.open_part(instance)->session;
        const auto& packets=session.calculated_boundaries();
        const auto v=check_mass(session.document(),packets);
        const auto bounds=solid(packets.back(),2);
        const bool locked=row.name.ends_with("-C");
        const auto expected=metal+pi*wire_radius*wire_radius*(locked?wc:wo);
        std::cout<<code<<" "<<row.name<<" expected "<<expected<<" volume "<<v
            <<" Y "<<bounds[1]<<" .. "<<bounds[4]<<" Z "<<bounds[5]<<std::endl;
        require(std::abs(v-expected)<.05&&session.document().user_parameters.at("stock")==code,
            "Linch pin stock or volume mismatch");
        require(bounds[5]-bounds[2]<=52.001&&bounds[5]-bounds[2]>50.7&&
            pin_families::close(bounds[4],h+p.length)&&(locked?bounds[3]<11:bounds[3]>45),
            "Wrong linch pin position");
    }
}
void linch_series(const fs::path& dir) {
    for(const auto& row:sizes) {
        const auto stem="LP-DIN11023-D"+padded(row.nominal,2)+"x"+value(row.length);
        const auto out=dir/(stem+"-generated.prtz");
        linch(out,row);
        auto part=Part::load(out);
        part.name=stem;
        const auto source=linch_root/(stem+".prtz");
        part.document_id=fs::exists(source)?Part::load(source).document_id:kernel::make_stable_id();
        part.family_table=document::serialize_family_table({});
        require(part.history.back().name=="O"&&part.history.back().suppressed,"Expected open ring last");
        workspace::Workspace live;
        const auto id=part.document_id;
        live.add_part(std::move(part));
        calculate(live,id);
        const auto& session=live.open_part(id)->session;
        const auto volume=check_mass(session.document(),session.calculated_boundaries());
        const auto file=dir/(stem+".prtz");
        require(!fs::exists(file),"Existing linchpin");
        session.document().save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> bodies;
        const auto copy=Part::load(file,&bodies);
        solid(bodies.back(),2);
        require(pin_families::close(volume,check_mass(copy,bodies)),"Linchpin volume changed");
    }
}

void bounds(const fs::path& dir) {
    for(const auto& item:fs::recursive_directory_iterator(dir)) {
        const auto file=item.path();
        if(file.extension()!=".prtz")continue;
        std::vector<kernel::BodyResult> bodies;
        auto p=Part::load(file,&bodies);
        const auto volume=check_mass(p,bodies);
        const auto n=file.filename().string().starts_with("LP-DIN11023")?2:1;
        const auto box=solid(bodies.back(),n);
        const auto id=p.document_id;
        workspace::Workspace live;
        live.add_part(std::move(p));
        calculate(live,id);
        const auto& session=live.open_part(id)->session;
        const auto& regenerated=session.calculated_boundaries();
        require(pin_families::close(volume,check_mass(session.document(),regenerated)),"Changed mass");
        const auto after=solid(regenerated.back(),n);
        for(std::size_t k=0;k<6;++k)
            require(std::abs(box[k]-after[k])<2.e-6,"Changed limits");
        std::cout<<nlohmann::json{{"file",file.filename().string()},{"box",box},{"volume",volume}}.dump()<<std::endl;
    }
}
} // namespace retainers
