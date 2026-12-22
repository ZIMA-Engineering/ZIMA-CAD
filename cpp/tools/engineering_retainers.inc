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
        const auto pin=Part::load("config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/03-DOWELS/02-SOFT/DP-ISO2338-D08.0x032.prtz");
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
        static_cast<void>(workspace::set_family_table(live,id,table));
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
constexpr double wire=1.38, gap=.04, bend=1.5, extension=3.2;
constexpr double eye=2.8-wire, rise=6.4-2.8;
constexpr double neck=(rise*rise-eye*eye+gap*gap/4)/(2*eye-gap);
const double alpha=std::atan2(rise,neck+gap/2);
const double pi=std::acos(-1.);
const double centroid=4*wire/(3*pi);

void split(const fs::path& out) {
    Model m(out.stem().string(),"ISO 1234",labels({"Závlačka","Split pin","Splint","Goupille fendue","Шплинт","Copiglia","Zawleczka"}));
    m.table.instances={
        {"ISO1234-3.2x32-B",{}, {},false,labels({"Ohnutá","Bent","Gebogen","Pliée","Разогнутый","Piegata","Rozgięta"})},
        {"ISO1234-3.2x32-S",{}, {},false,labels({"Rovná","Straight","Gerade","Droite","Прямой","Diritta","Prosta"})}};
    for(auto& row:m.table.instances)for(auto& [lang,label]:row.labels)label="3.2x32 - "+label;
    for(int i=0;i<2;++i) {
        auto row=m.table.instances[i];
        row.name.replace(row.name.find("x32"),3,"x40");
        for(auto& [lang,label]:row.labels)label.replace(3,3,"x40");
        m.table.instances.push_back(std::move(row));
    }
    // The shaft axis is X. Measure the straight catalogue length along Z,
    // from the eye-side intersection of the shank and the shaft surface.
    auto& guide=m.part.history.emplace_back(Part::create_sketch_container());
    guide.name="ØD × L";
    m.part.insert_history_entry(document::PartHistoryKind::Feature,guide.id);
    auto& section=m.part.sketches.emplace_back();
    section.id=kernel::make_stable_id();
    section.name=guide.name;
    section.owner_container_id=guide.id;
    section.plane=Plane::YZ;
    section.plane_auto=false;
    const auto circle=section.add_circle(0,0,10,true);
    section.set_point_fixed(section.circles.back().center_point_id,true);
    auto diameter=section.create_circle_diameter_dimension(circle);
    diameter.lower_limit=14;
    diameter.upper_limit=36;
    section.apply_dimension(diameter);
    const auto gauge=section.add_segment(0,-10,0,22,1.e-8,true);
    const auto start=section.segments.back().first_point_id;
    static_cast<void>(section.add_point_on_line_constraint(start,"sketch_axis:y"));
    static_cast<void>(section.add_point_on_circle_constraint(start,circle));
    static_cast<void>(section.add_segment_constraint(gauge,sketcher::ConstraintKind::Vertical));
    auto size=section.create_segment_dimension(gauge);
    size.prefix="L = ";
    section.apply_dimension(size);
    const auto diameter_id=m.symbol(section.id,"dimension:"+diameter.id);
    const auto length_id=m.symbol(section.id,"dimension:"+size.id);
    m.table.columns.push_back(length_id);
    m.table.bindings[length_id]={"dimension",section.id,"dimension:"+size.id};
    for(auto& row:m.table.instances)row.values[length_id]=row.name.find("x40")!=std::string::npos?"40":"32";
    auto& shank=m.add("D / 2",Plane::XY,0);
    shank.feature.symmetric=true;
    shank.feature.sides[0].length=10;
    for(int dir:{1,-1})half_disk(m.sketch(),dir*gap/2,wire,dir>0);
    const auto half=m.dim("side0_length");
    m.drive("side0_length",diameter_id+" / 2");
    m.program<<"stock = \"3.2x\" & "<<length_id<<"\n";
    // Conservative envelope for both states. The longer tip must clear the eye.
    m.program<<"require(2 * "<<half<<" >= "<<length_id<<" / 2 - 2)\n";
    m.program<<"require("<<length_id<<" - 2 * "<<half<<" >= 4)\n";
    // External tangency of two arcs on either side of the eye.
    for(int dir:{1,-1}) {
        m.add(dir>0?"E1":"E2",Plane::XY,-10);
        half_disk(m.sketch(),dir*gap/2,wire,dir>0);
        m.axis(dir*(neck+gap/2),alpha*180/pi,true);
        m.drive("profile_offset","-"+half);
    }
    for(int dir:{1,-1}) {
        m.add(dir>0?"E3":"E4",Plane::XY,-10-rise);
        half_disk(m.sketch(),dir*eye,wire,dir>0);
        m.axis(0,alpha*180/pi,false);
        if(dir>0) {
            auto& opposite=m.feature().feature.sides[1];
            opposite.operation=Operation::Revolution;
            opposite.angle_degrees=180;
        }
        m.drive("profile_offset","-"+half+" - 3.6");
    }
    for(int dir:{1,-1}) {
        const double length=32+(dir>0?extension:0);
        const auto free=length_id+(dir>0?" + 3.2":"")+" - 2 * "+half;
        auto& straight=m.add(dir>0?"S1":"S2",Plane::XY,10);
        half_disk(m.sketch(),dir*gap/2,wire,dir>0);
        straight.feature.sides[0].length=length-20;
        m.drive("profile_offset",half);
        m.drive("side0_length",free);
        m.state(false);
        m.add(dir>0?"B1":"B2",Plane::XY,10);
        half_disk(m.sketch(),dir*gap/2,wire,dir>0);
        // A tight lead-out is internally tangent to the circular wrap.
        // Its centre is at (±1.52, D/2) in the shaft's YZ section.
        const double phi=std::atan2(bend+gap/2,10.);
        const auto tilt="atan2(1.52, "+half+")";
        m.axis(dir*(bend+gap/2),90+phi*180/pi,false);
        const auto lead=m.dim("side0_angle");
        m.drive("side0_angle","acos(0) + "+tilt);
        m.drive("profile_offset",half);
        m.state(true);
        const auto radius=10/std::cos(phi)+bend;
        auto& tail=m.add(dir>0?"T1":"T2",Plane::XZ,0);
        tail.placement.rotation_x=tail.placement.absolute_rotation_x=-dir*12.3;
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
        const auto sweep=(length-20-(pi/2+phi)*(bend-centroid))/(radius-centroid);
        // A fixed section strictly inside every supported wrap avoids moving
        // the attachment. Drive the two revolution limits independently.
        auto& back=tail.feature.sides[1];
        back.operation=Operation::Revolution;
        back.angle_degrees=12.3-phi*180/pi;
        m.axis(0,sweep*180/pi-back.angle_degrees,dir<0);
        const auto backward=m.dim("side1_angle");
        m.drive("side1_angle","acos(-1) * (12.3 / 180) - "+tilt);
        m.program<<radial<<" = "<<half<<" / cos("<<tilt<<") + 1.5\n";
        // Preserve the developed length at the centroid of each half-disk.
        m.program<<m.dim("side0_angle")<<" = ("<<free<<" - "<<lead<<" / acos(-1) * pi * "<<r
                 <<" * (1.5 / 1.38 - 4 / (3 * pi))) / ("<<radial<<" - 4 * "<<r
                 <<" / (3 * pi)) * acos(-1) / pi - "<<backward<<"\n";
        m.state(true);
    }
    m.save(out);
}

void verify_split(const fs::path& file) {
    std::vector<kernel::BodyResult> bodies;
    auto part=Part::load(file,&bodies);
    const auto area=pi*wire*wire/2;
    const auto loop=2*alpha*(neck-centroid)+(pi+2*alpha)*(eye+centroid);
    const auto expected=area*(2*32+extension+loop);
    std::cout<<"Expected "<<expected<<" generic "<<check_mass(part,bodies)<<std::endl;
    require(pin_families::close(expected,check_mass(part,bodies)),"Generic volume changed");
    solid(bodies.back());
    const auto id=part.document_id;
    const auto table=document::parse_family_table(part.family_table);
    require(table.instances.size()==4,"Missing split pin state");
    const auto input=part.sketches.front().dimensions.front();
    require(input.lower_limit==14&&input.upper_limit==36,"Lost shaft limits");
    for(double rejected:{13.99,36.01}) {
        auto probe=part.sketches.front();
        require(!probe.set_dimension_value(input.id,rejected)&&probe.dimensions.front()==input,
            "An out-of-range shaft was accepted");
    }
    for(double half:{10.,8.,12.,7.,9.,14.,14.05,18.,8.99})for(const auto& row:table.instances) {
        auto source=part;
        if(half!=10)require(source.sketches.front().set_dimension_value(input.id,2*half),"Shaft edit failed");
        workspace::Workspace live;
        live.add_part(std::move(source));
        const bool longer=row.name.find("x40")!=std::string::npos;
        const double size=longer?40:32;
        if(size-2*half<4||2*half<size/2-2) {
            bool refused=false;
            try {static_cast<void>(workspace::open_family_instance(live,engine,id,row.name,false));}
            catch(const std::exception& e){refused=std::string(e.what()).find("required condition")!=std::string::npos;}
            require(refused,"Short pin was not rejected by the relation");
            continue;
        }
        const auto code=workspace::open_family_instance(live,engine,id,row.name,false);
        const auto& session=live.open_part(code)->session;
        for(const auto& [key,reason]:session.calculated_boundaries().back().calculation_errors)std::cerr<<key<<" "<<reason<<std::endl;
        const double volume=check_mass(session.document(),session.calculated_boundaries());
        std::cout<<row.name<<" shaft "<<2*half<<" volume "<<volume<<std::endl;
        const auto& member=session.document();
        const auto& guide=member.sketches.front();
        const auto& gauge=guide.segments.front();
        const auto* start=guide.find_point(gauge.first_point_id);
        const auto* end=guide.find_point(gauge.second_point_id);
        require(guide.plane==Plane::YZ&&start&&end&&std::abs(start->x)<1.e-7&&std::abs(end->x)<1.e-7&&
            std::abs(start->y+half)<1.e-7&&std::abs(end->y+half-size)<1.e-7&&
            std::abs(guide.circles.front().radius-half)<1.e-7,"Invalid longitudinal gauge");
        require(pin_families::close(member.history.at(1).feature.sides[0].length,half),"Wrong shaft diameter");
        require(member.user_parameters.at("stock")==(longer?"3.2x40":"3.2x32")&&member.user_parameters.at("standard")=="ISO 1234",
            "Wrong split pin stock or standard");
        const auto box=solid(session.calculated_boundaries().back());
        const auto folded=row.name.ends_with("-B");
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
        if(folded)require(outer-wire>half&&outer-wire-half<.29,"Invalid shaft clearance");
        require(near(box[0],-wire)&&near(box[3],wire)&&near(box[2],-half-6.4)
                &&near(box[5],folded?half+bend:size+extension-half)
                &&near(box[1],folded?-width(0):-eye-wire)
                &&near(box[4],folded?width(extension):eye+wire),
            "Incorrect eye or leg extent");
        require(pin_families::close(volume,area*(2*size+extension+loop)),"Split pin volume changed");
    }
}
// Simplified two-solid assembly envelope. The shank is along +Y and the
// round wire pivots about Z inside a clearance bore in the head.
struct Linch {
    int nominal;
    double shaft,length,depth,width;
};
constexpr Linch sizes[]{{6,5.5,42,14,9},{8,7.5,42,15,9},{10,9.5,45,15,12},{12,11,45,15,14}};

void linch(const fs::path& out,const Linch& p) {
    Model m(out.stem().string(),"DIN 11023",labels({"Zákolník","Linch pin","Klappstecker","Goupille à anneau",
        "Стопорный палец с кольцом","Spina a scatto","Przetyczka z pierścieniem"}));
    const auto code=std::to_string(p.nominal)+"x"+std::to_string(int(p.length));
    m.table.instances={
        {code+"-C",{}, {},false,labels({"Zavřený","Closed","Geschlossen","Fermée","Закрыт","Chiusa","Zamknięta"})},
        {code+"-O",{}, {},false,labels({"Otevřený","Open","Geöffnet","Ouverte","Открыт","Aperta","Otwarta"})}};
    const double height=14, radius=24.2, wire_radius=1.8;
    const double closed=std::asin((p.shaft/2+wire_radius+.45)/(2*radius));
    const double inner=radius-wire_radius;
    const double bore=radius-std::sqrt(inner*inner-p.width*p.width/4)+.15;
    auto& shaft=m.add("L",Plane::XZ,height/2);
    static_cast<void>(m.sketch().add_circle(0,0,p.shaft/2));
    shaft.feature.sides[0].length=p.length;
    m.program<<"stock = \""<<p.nominal<<"x\" & "<<m.dim("side0_length")<<"\n";
    auto& head=m.add("H",Plane::XY,0);
    head.feature.symmetric=true;
    head.feature.sides[0].length=p.width/2;
    const double a=p.depth/2,h=height/2;
    for(const int d:{1,-1}) {
        static_cast<void>(m.sketch().add_segment(-d*a,-d*h,d*a,-d*h));
        static_cast<void>(m.sketch().add_segment(d*a,-d*h,d*a,d*h));
    }
    static_cast<void>(m.sketch().add_circle(0,0,bore));
    for(bool locked:{true,false}) {
        const double t=locked?closed:100*pi/180;
        const double x=std::sin(t)*radius,y=std::cos(t)*radius;
        auto& ring=m.add(locked?"C":"O",Plane::XY,0);
        auto& s=m.sketch();
        static_cast<void>(s.add_circle(0,0,wire_radius));
        const auto axis=s.add_segment(x-y,y+x,x+y,y-x,1e-8,true);
        s.set_segment_centerline(axis,true);
        ring.feature.axis_segment_id=axis;
        ring.feature.sides[0].operation=Operation::Revolution;
        ring.feature.sides[0].angle_degrees=360;
        m.state(locked);
    }
    m.save(out);
    auto part=Part::load(out);
    const auto id=part.document_id;
    const auto table=document::parse_family_table(part.family_table);
    const double expected=pi*p.shaft*p.shaft/4*p.length+(height*p.depth-pi*bore*bore)*p.width
        +2*pi*pi*radius*wire_radius*wire_radius;
    require(table.instances.size()==2,"Wrong linch pin state count");
    for(const auto& row:table.instances) {
        workspace::Workspace live;
        live.add_part(part);
        const auto instance=workspace::open_family_instance(live,engine,id,row.name,false);
        const auto& session=live.open_part(instance)->session;
        const auto& packets=session.calculated_boundaries();
        const auto v=check_mass(session.document(),packets);
        const auto bounds=solid(packets.back(),2);
        const auto angle=row.name.ends_with("-C")?closed:100*pi/180;
        std::cout<<code<<" "<<row.name<<" expected "<<expected<<" volume "<<v
            <<" Y "<<bounds[1]<<" .. "<<bounds[4]<<" Z "<<bounds[5]<<std::endl;
        require(pin_families::close(v,expected)&&session.document().user_parameters.at("stock")==code,
            "Linch pin stock or volume mismatch");
        require(pin_families::close(bounds[5]-bounds[2],52)&&pin_families::close(bounds[4],std::max(height/2+p.length,2*radius*std::cos(angle)+wire_radius))
                &&pin_families::close(bounds[3],std::max(a,2*radius*std::sin(angle)+wire_radius)),
            "Wrong linch pin position");
    }
}
void linch_series(const fs::path& dir) {
    for(const auto& row:sizes)
        linch(dir/("LP-DIN11023-D"+std::to_string(row.nominal)+"x"+std::to_string(int(row.length))+"-generated.prtz"),row);
}
} // namespace retainers
