// Author and re-open the native Parts from the same rows as the reference pages.
namespace sections {
using namespace bearings;

void extrude(Model& m,std::string name,Dim length,bool cut=false) {
    auto& f=m.add(std::move(name),Plane::YZ,0);
    if(cut)f.combine_mode=document::CombineMode::Subtract;
    f.feature.sides[0].length=length.v;
    if(!length.expr.empty())m.drive("side0_length",length.expr);
}

void bore(Model& m,Dim diameter) {
    auto& s=m.sketch();
    const auto id=s.add_circle(0,0,diameter.v/2);
    s.set_point_fixed(s.circles.back().center_point_id,true);
    drive(m,s.create_circle_diameter_dimension(id),diameter);
}

void hexagon(Model& m,const Dim& width) {
    auto& s=m.sketch();
    // Start at the left vertex as in the original stock profiles. S measures across flats.
    const double radius=width.v/std::sqrt(3.);
    const auto hex=s.add_regular_polygon(0,0,-radius,0,6);
    const auto center=s.circles.back().center_point_id;
    s.set_point_fixed(center,true);
    static_cast<void>(s.add_segment_constraint(hex.segment_ids[1],sketcher::ConstraintKind::Horizontal));
    drive(m,s.create_circle_radius_dimension(hex.support_circle_id),Dim(radius,width.expr+" / sqrt(3)"));
}

void stock(Model& m,std::string prefix,const std::vector<Dim>& dims) {
    m.program<<"stock = \""<<prefix<<"\"";
    for(std::size_t i=0;i<dims.size();++i)m.program<<(i?" & \"x\" & ":" & ")<<dims[i].expr;
    m.program<<"\n";
}

std::string seal_color(const std::string& kind) {
    if(kind=="oring"||kind=="shaft")return "#191B1E";
    if(kind=="piston"||kind=="rod")return "#0078D4";
    return {};
}

void build(const fs::path& out,const Json& def,const Json& rows,const Names& names) {
    const auto kind=def.at("kind").get<std::string>();
    const auto code=out.stem().string();
    Model m(code,def.at("standard").get<std::string>(),names);
    if(const auto color=seal_color(kind);!color.empty())
        m.part.body_color=m.part.appearance.body.color=color;
    if(def.contains("material")) {
        const auto mat=document::load_material_library(fs::path("config/materials/08_elastomers")/(def.at("material").get<std::string>()+".matz"));
        m.part.physical_parameters=mat.properties;
        m.part.physical_parameter_units=mat.units;
        m.part.material_parameter_descriptions=mat.descriptions;
    }
    m.program<<"material = material.name\n";
    if(kind=="rail") {
        extrude(m,"Rail",Dim(1000,""));
        auto& s=m.sketch();
        for(const auto& item:def.at("outline")) {
            if(item.size()==4)static_cast<void>(s.add_segment(item[0],item[1],item[2],item[3]));
            else static_cast<void>(s.add_arc(item[4],item[5],item[0],item[1],item[2],item[3],false,1e-8,item[6].get<bool>()));
        }
        m.program<<"stock = \""<<rows[0][0].get<std::string>()<<"x\" & "<<m.dim("side0_length")<<"\n";
    } else {
        const auto a=inputs(m,rows,Series{"","","",rows[0][0].get<std::string>(),{},0,{}},false);
        const Dim d=a[0];
        if(kind=="round"||kind=="hex"||kind=="flat"||kind=="square"||kind=="tube"||kind=="sheet") {
            extrude(m,"Stock",kind=="sheet"?a[2]:Dim(1000,""));
            if(kind=="round"||kind=="tube") {
                bore(m,d);
                if(kind=="tube")bore(m,d-2*a[1]);
            } else if(kind=="hex") {
                hexagon(m,d);
            } else {
                const auto y=.5*(kind=="square"?d:a[1]);
                ring(m,-.5*d,.5*d,-y,y);
            }
            auto dims=a;
            if(kind!="sheet")dims.emplace_back(1000,m.dim("side0_length"));
            stock(m,kind=="round"||kind=="tube"?"Ø":kind=="hex"?"S":"",dims);
        } else if(kind=="km") {
            const auto r=a[2]*.5,h=a[4],b=a[5]*.5,t=a[6];
            m.add("Nut",Plane::XY,0);
            polygon(m,{{0,d*.5},{h,d*.5},{h,a[3]*.5},{h-.5*(r-a[3]*.5),r},{0,r}});
            m.axis(0,360);
            extrude(m,"Spanner slots",h,true);
            ring(m,-b,b,r-t,r+1);ring(m,-b,b,-r-1,-r+t);
            ring(m,r-t,r+1,-b,b);ring(m,-r-1,-r+t,-b,b);
            stock(m,"M",{d,a[1]});
        } else if(kind=="mb") {
            const auto r=a[2]*.5,w=a[3]*.5,b=a[5]*.5,h=a[6];
            extrude(m,"Washer",h);
            bore(m,d);bore(m,a[2]);
            extrude(m,"Key",h);
            ring(m,a[4]-.5*d,r-.5,-w,w);
            extrude(m,"Tab",h);
            // The outside diameter is measured over the corners of the flat tab.
            const auto square=.25*a[1]*a[1]-b*b;
            const Dim reach(std::sqrt(square.v),"sqrt("+square.expr+")");
            ring(m,-reach,-r+.5,-b,b);
            pattern(m,std::stoi(rows.front().back().get<std::string>()));
            m.feature().name="Locking tabs";
            stock(m,"Ø",{d,a[1],h});
        } else if(kind=="oring") {
            m.add("O-ring",Plane::XY,0);
            circle(m,.5*(d+a[1]),a[1]*.5);m.axis(0,360);
            stock(m,"Ø",a);
        } else {
            const auto l=d*.5,u=a[1]*.5,h=a[2],t=u-l;
            m.add("Section",Plane::XY,0);
            if(kind=="flange")polygon(m,{{0,l},{h,l},{h,u},{a[4],u},{a[4],.5*a[3]},{0,.5*a[3]}});
            else if(kind=="shaft")polygon(m,{{0,u},{0,l+t*.38},{h*.42,l},{h*.74,l+t*.15},
                {h*.55,l+t*.39},{h*.34,l+t*.33},{h*.22,l+t*.53},{h*.22,u-t*.2},{h,u-t*.2},{h,u}});
            else if(kind=="rod"||kind=="piston") {
                const bool piston=kind=="piston";
                polygon(m,{{0,l},{(piston?.78:1)*h,l},{(piston?.78:1)*h,l+t*.16},
                    {.35*h,l+t*.4},{.35*h,u-t*.4},{(piston?1:.78)*h,u-t*.16},{(piston?1:.78)*h,u},{0,u}});
            } else {
                require(kind=="bush"||kind=="thrust","Unknown section "+kind);
                ring(m,0,h,l,u);
            }
            m.axis(0,360);
            stock(m,"Ø",{d,a[1],a[2]});
        }
    }
    m.save(out);
}

void catalogue(const fs::path& root,bool verify,const std::string& filter) {
    std::ifstream input("tools/data/remaining-tables.json");
    auto data=Json::parse(input);
    std::ifstream fasteners("tools/data/fastener-tables.json");
    const auto fast=Json::parse(fasteners);
    for(auto page:fast.at("pages"))if(page.contains("models")){
        page["path"]="05-FASTENERS/"+page.at("path").get<std::string>();
        const auto key=page.at("title").get<std::string>();
        data["labels"][key]=fast.at("labels").at(key);
        data["pages"].push_back(std::move(page));
    }
    for(const auto& file:fs::directory_iterator("config/materials/08_elastomers"))
        if(file.path().extension()==".matz")static_cast<void>(document::load_material_library(file.path()));
    int checked=0;
    for(const auto& page:data.at("pages"))if(page.contains("models"))for(const auto& def:page.at("models")) {
        const auto stem=def.at("stem").get<std::string>();
        const auto kind=def.at("kind").get<std::string>();
        if(!filter.empty()&&filter!=stem&&filter!=kind)continue;
        const auto folder=page.at("path").get<std::string>();
        const auto out=root/(verify?folder:stem)/(stem+(kind=="rail"?".prtz":"-generated.prtz"));
        Json rows=Json::array();
        for(const auto& item:page.at("rows")) {
            if(def.contains("match")&&item.at(def.at("field").get<int>())!=def.at("match"))continue;
            auto row=item;
            row.erase(row.begin()+def.at("dimensions").get<int>()+1,row.end());
            rows.push_back(row);
        }
        Names names;
        for(std::size_t i=0;i<data.at("languages").size();++i)
            names[data.at("languages")[i].get<std::string>()]=data.at("labels").at(page.at("title").get<std::string>())[i];
        std::cerr<<stem<<" "<<rows.size()<<std::endl;
        require(!rows.empty(),"Missing catalogue rows");
        if(!verify)build(out,def,rows,names);
        auto part=Part::load(out);
        const auto id=part.document_id;
        workspace::Workspace live;
        live.add_part(part);
        calculate(live,id);
        if(kind!="rail")require(document::parse_family_table(part.family_table).instances.size()==rows.size(),"Missing Family rows");
        for(const auto& row:rows) {
            const auto code=kind=="rail"?id:workspace::open_family_instance(live,engine,id,row[0].get<std::string>(),false);
            const auto& session=live.open_part(code)->session;
            const auto& bodies=session.calculated_boundaries();
            if(const auto color=seal_color(kind);!color.empty())
                require(session.document().body_color==color&&session.document().appearance.body.color==color,
                        "Wrong seal color "+stem);
            const auto v=check_mass(session.document(),bodies);
            const auto box=solid(bodies.back());
            const auto n=[&](int i){return std::stod(row.at(i).get<std::string>());};
            const double pi=std::acos(-1.),d=n(1);
            double volume=0,length=1000;
            if(kind=="round")volume=pi*d*d*250;
            else if(kind=="square")volume=d*d*1000;
            else if(kind=="hex") {
                const auto& s=session.document().sketches.back();
                const auto count=[&](sketcher::ConstraintKind type) {
                    return std::count_if(s.constraints.begin(),s.constraints.end(),
                        [type](const auto& c){return !c.suppressed&&c.kind==type;});
                };
                require(s.segments.size()==6&&s.circles.size()==1&&s.circles.front().construction&&
                        count(sketcher::ConstraintKind::PointOnCircle)==6&&
                        count(sketcher::ConstraintKind::EqualLength)==5&&
                        count(sketcher::ConstraintKind::Horizontal)==1,"Missing regular hexagon constraints");
                const double r=d/std::sqrt(3.);
                require(std::abs(box[1]+r)<1e-5&&std::abs(box[4]-r)<1e-5&&
                        std::abs(box[2]+d*.5)<1e-5&&std::abs(box[5]-d*.5)<1e-5,
                        "Incorrect hexagon orientation or width across flats");
                volume=std::sqrt(3.)*.5*d*d*length;
            }
            else if(kind=="flat")volume=d*n(2)*1000;
            else if(kind=="tube")volume=pi*n(2)*(d-n(2))*1000;
            else if(kind=="sheet"){length=n(3);volume=d*n(2)*length;}
            else if(kind=="rail"){
                require(std::abs(box[2])<1e-5&&std::abs(box[5]-d)<1e-5&&std::abs(box[4]-n(2)*.5)<1e-5,"Rail foot / envelope");
                require(std::abs(v/n(5)/100000.-1)<.01,"Rail section area "+std::to_string(v/100000.));
            } else if(kind=="oring"){length=n(2);volume=pi*pi*n(2)*n(2)*(d+n(2))*.25;}
            else if(kind=="km")length=n(5);
            else if(kind=="mb")length=n(7);
            else {
                length=n(3);
                if(kind=="bush"||kind=="thrust"||kind=="flange"){
                    volume=pi*.25*(n(2)*n(2)-d*d)*length;
                    if(kind=="flange")volume+=pi*.25*(n(4)*n(4)-n(2)*n(2))*n(5);
                }
                require(std::abs(box[4]*2-(kind=="flange"?n(4):n(2)))<1e-5,"Incorrect outer diameter");
            }
            require(std::abs(box[3]-box[0]-length)<1e-5,"Wrong section length "+std::to_string(box[3]-box[0]));
            require(!volume||std::abs(v/volume-1)<1e-6,"Incorrect volume "+std::to_string(v)+" vs "+std::to_string(volume));
            require(!session.document().user_parameters.at("stock").empty(),"Missing stock");
            if(row==rows.front()) {
                const auto& base=live.open_part(id)->session;
                require(pin_families::close(v,check_mass(base.document(),base.calculated_boundaries())),"Generic differs");
                std::cout<<Json{{"file",out.filename().string()},{"box",box},{"volume",v},{"path",folder},
                    {"density",std::stod(session.document().physical_parameters.at("MASS_DENSITY"))}}.dump()<<std::endl;
            }
            ++checked;
        }
    }
    require(checked>0,"Unknown section");
    std::cerr<<checked<<" catalogue sizes verified\n";
}
} // namespace sections
