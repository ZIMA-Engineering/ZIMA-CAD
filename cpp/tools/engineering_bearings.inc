// Native bearing Families. The common mounting dimensions drive all features.
namespace bearings {
using namespace retainers;
using Json=nlohmann::json;

struct Series {
    std::string folder,stem,standard,example;
    Names names;
    int count;
    std::string closure;
};
const auto radial=labels({"Jednořadé kuličkové ložisko","Deep groove ball bearing","Rillenkugellager",
    "Roulement rigide à billes","Радиальный шарикоподшипник","Cuscinetto radiale a sfere","Łożysko kulkowe zwykłe"});
const std::vector<Series> types{
    {"01-BALL","BB-ISO15","ISO 15","6205",radial,9},
    {"01-BALL","BB-ISO15-2Z","ISO 15","6205",radial,9,"2Z"},
    {"01-BALL","BB-ISO15-2RS","ISO 15","6205",radial,9,"2RS"},
    {"01-BALL","TB-ISO104","ISO 104","51105",
        labels({"Axiální kuličkové ložisko","Thrust ball bearing","Axial-Rillenkugellager","Butée à billes",
                "Упорный шарикоподшипник","Cuscinetto assiale a sfere","Łożysko kulkowe wzdłużne"}),12},
    {"02-CYLINDRICAL","CRB-ISO15-NU","ISO 15","NU205",
        labels({"Válečkové ložisko","Cylindrical roller bearing","Zylinderrollenlager","Roulement à rouleaux cylindriques",
                "Цилиндрический роликоподшипник","Cuscinetto a rulli cilindrici","Łożysko walcowe"}),14},
    {"03-NEEDLE","NR-ISO3030-K","ISO 3030","K25×30×17",
        labels({"Jehlová klec","Needle roller and cage assembly","Nadelkranz","Cage à aiguilles",
                "Игольчатый сепаратор с роликами","Gabbia a rullini","Złożenie igiełkowe"}),32},
    {"04-TAPERED","TRB-ISO355","ISO 355","30205",
        labels({"Kuželíkové ložisko","Tapered roller bearing","Kegelrollenlager","Roulement à rouleaux coniques",
                "Конический роликоподшипник","Cuscinetto a rulli conici","Łożysko stożkowe"}),12},
    {"05-SPHERICAL","SRB-ISO15","ISO 15","22206",
        labels({"Soudečkové ložisko","Spherical roller bearing","Pendelrollenlager","Roulement à rotule sur rouleaux",
                "Сферический роликоподшипник","Cuscinetto orientabile a rulli","Łożysko baryłkowe"}),12}
};

struct Dim {
    double v;
    std::string expr;
    Dim(double n):v(n),expr(value(n)) {}
    Dim(double n,std::string x):v(n),expr(std::move(x)) {}
};
Dim operator+(const Dim& a,const Dim& b){return {a.v+b.v,"("+a.expr+" + "+b.expr+")"};}
Dim operator-(const Dim& a,const Dim& b){return {a.v-b.v,"("+a.expr+" - "+b.expr+")"};}
Dim operator-(const Dim& a){return {-a.v,"(-"+a.expr+")"};}
Dim operator*(const Dim& a,const Dim& b){return {a.v*b.v,"("+a.expr+" * "+b.expr+")"};}
using Point=std::pair<Dim,Dim>;

std::vector<Dim> inputs(Model& m,const Json& rows,const Series& series,bool bearing=true) {
    auto& guide=m.part.history.emplace_back(Part::create_sketch_container());
    guide.name="Boundary dimensions";
    m.part.insert_history_entry(document::PartHistoryKind::Feature,guide.id);
    auto& s=m.part.sketches.emplace_back();
    s.id=kernel::make_stable_id();
    s.name=guide.name;
    s.owner_container_id=guide.id;
    s.plane=Plane::YZ;
    s.plane_auto=false;
    const auto example=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return r.at(0)==series.example;});
    require(example!=rows.end(),"Missing bearing size");
    std::vector<Dim> dimensions;
    // The final column on ring families drives the fillet directly, outside the guide Sketch.
    const bool rounded=bearing&&series.folder!="03-NEEDLE";
    const auto end=example->size()-(rounded?1:0);
    for(std::size_t i=1;i<end;++i) {
        const double n=std::stod(example->at(i).get<std::string>());
        const auto d=[&]{
            if(bearing&&i<=2) {
                const auto c=s.add_circle(0,0,n/2,true);
                s.set_point_fixed(s.circles.back().center_point_id,true);
                return s.create_circle_diameter_dimension(c);
            }
            const double y=4.*(bearing?i-3:i);
            const auto seg=s.add_segment(0,y,n,y,1e-8,true);
            s.set_point_fixed(s.segments.back().first_point_id,true);
            static_cast<void>(s.add_segment_constraint(seg,sketcher::ConstraintKind::Horizontal));
            return s.create_segment_dimension(seg,sketcher::DimensionKind::DistanceX);
        }();
        s.apply_dimension(d);
        const auto key=m.symbol(s.id,"dimension:"+d.id);
        dimensions.emplace_back(n,key);
        m.table.columns.push_back(key);
        m.table.bindings[key]={"dimension",s.id,"dimension:"+d.id};
    }
    for(const auto& item:rows) {
        require(item.size()==example->size(),"Inconsistent bearing row");
        auto& row=m.table.instances.emplace_back();
        if(rounded)row.values["R"]=item.back().get<std::string>();
        row.name=item.at(0).get<std::string>();
        for(std::size_t i=0;i<dimensions.size();++i)
            row.values[dimensions[i].expr]=item.at(i+1).get<std::string>();
    }
    if(!bearing)return dimensions;
    const std::string suffix=series.closure.empty()?"":"-"+series.closure;
    for(auto& row:m.table.instances)row.name+=suffix;
    m.program<<"stock = \"Ø\" & "<<dimensions[0].expr<<" & \"x\" & "<<dimensions[1].expr
             <<" & \"x\" & "<<dimensions[2].expr<<(suffix.empty()?"":" & \" "+series.closure+"\"")<<"\n";
    m.program<<"require("<<dimensions[1].expr<<" > "<<dimensions[0].expr<<")\n";
    return dimensions;
}

void drive(Model& m,const sketcher::SketchDimension& d,const Dim& x) {
    auto& s=m.sketch();
    s.apply_dimension(d);
    m.program<<m.symbol(s.id,"dimension:"+d.id)<<" = "<<x.expr<<"\n";
}

void coordinate(Model& m,const std::string& id,const std::string& axis,const Dim& x) {
    auto& s=m.sketch();
    if(x.v==0)static_cast<void>(s.add_point_on_line_constraint(id,axis));
    else drive(m,s.create_axis_dimension(id,axis),x);
}

void polygon(Model& m,const std::vector<Point>& points) {
    auto& s=m.sketch();
    std::vector<std::string> ids;
    for(std::size_t i=0;i<points.size();++i) {
        const auto& [x,y]=points[i];
        const auto& [u,v]=points[(i+1)%points.size()];
        static_cast<void>(s.add_segment(x.v,y.v,u.v,v.v));
        ids.push_back(s.segments.back().first_point_id);
    }
    for(std::size_t i=0;i<points.size();++i) {
        coordinate(m,ids[i],"sketch_axis:y",points[i].first);
        coordinate(m,ids[i],"sketch_axis:x",points[i].second);
    }
}

void ring(Model& m,Dim left,Dim right,Dim low,Dim high) {
    polygon(m,{{left,low},{right,low},{right,high},{left,high}});
}

void circle(Model& m,Dim pitch,Dim q,bool end=false) {
    auto& s=m.sketch();
    const auto id=s.add_circle(end?pitch.v:0,end?0:pitch.v,q.v);
    const auto center=s.circles.back().center_point_id;
    coordinate(m,center,end?"sketch_axis:x":"sketch_axis:y",0);
    coordinate(m,center,end?"sketch_axis:y":"sketch_axis:x",pitch);
    drive(m,s.create_circle_radius_dimension(id),q);
}

// The race has the ball's minor radius and a larger meridian radius
// of curvature at contact. Its two poles touch without a radial gap.
void raceways(Model& m,Dim p,Dim q,bool thrust) {
    auto& s=m.sketch();
    const auto major=q*std::sqrt(1.025);
    const auto id=thrust?s.add_ellipse(0,p.v,0,p.v+major.v,-q.v,p.v)
                        :s.add_ellipse(0,p.v,major.v,p.v,0,p.v+q.v);
    const auto center=s.ellipses.front().center_point_id;
    coordinate(m,center,"sketch_axis:y",0);
    coordinate(m,center,"sketch_axis:x",p);
    drive(m,s.create_ellipse_radius_dimension(id,true),major);
    drive(m,s.create_ellipse_radius_dimension(id,false),q);
    auto angle=s.create_ellipse_rotation_dimension(id);
    angle.locked=true;
    s.apply_dimension(angle);
}

void roller_axis(Model& m,Point a,Point b);

void ball(Model& m,Dim p,Dim q,bool thrust) {
    m.add("Ball",Plane::XY,0);
    auto& s=m.sketch();
    const double x=thrust?0:q.v,y=thrust?q.v:0;
    const auto seg=s.add_segment(-x,p.v-y,x,p.v+y);
    const auto arc=s.add_arc(0,p.v,-x,p.v-y,x,p.v+y,false,1e-8,false);
    const auto center=s.arcs.front().center_point_id;
    coordinate(m,center,"sketch_axis:y",0);
    static_cast<void>(s.add_segment_constraint(seg,thrust?sketcher::ConstraintKind::Vertical:
                                                         sketcher::ConstraintKind::Horizontal));
    static_cast<void>(s.add_midpoint_constraint(center,seg));
    drive(m,s.create_arc_radius_dimension(arc),q);
    coordinate(m,center,"sketch_axis:x",p);
    if(thrust)revolve(m,0,-6,0,-2,360);
    else roller_axis(m,{-6,p},{6,p});
}

void pattern(Model& m,int count) {
    auto f=Part::create_sketch_container();
    f.name="Rolling elements";
    f.feature_kind=document::FeatureKind::DerivedCopy;
    f.derived_copy.source_ids={m.feature().id};
    kernel::PatternRequest request;
    request.circular=true;
    request.count=count;
    request.full_circle=true;
    request.axis={1,0,0};
    f.derived_copy.pattern=request;
    f.derived_copy.reference.owner_id=f.id+":origin";
    f.derived_copy.reference.semantic_key="origin:axis:x";
    m.part.history.push_back(f);
    m.part.insert_history_entry(document::PartHistoryKind::Feature,f.id);
}

void roller_axis(Model& m,Point a,Point b) {
    auto& s=m.sketch();
    const auto id=s.add_segment(a.first.v,a.second.v,b.first.v,b.second.v,1e-8,true);
    s.set_segment_centerline(id,true);
    const auto axis=s.segments.back();
    coordinate(m,axis.first_point_id,"sketch_axis:y",a.first);
    coordinate(m,axis.first_point_id,"sketch_axis:x",a.second);
    coordinate(m,axis.second_point_id,"sketch_axis:y",b.first);
    coordinate(m,axis.second_point_id,"sketch_axis:x",b.second);
    auto& f=m.feature().feature;
    f.axis_segment_id=id;
    f.sides[0].operation=Operation::Revolution;
    f.sides[0].angle_degrees=360;
}

constexpr double barrel_angle=.185;
void barrel(Model& m,Dim p,Dim h,int sign) {
    // The outer arc shares its center with the spherical raceway.
    constexpr double beta=barrel_angle,half=.105;
    auto& s=m.sketch();
    const auto radius=p+h*.24, offset=radius*std::cos(half)-p;
    const auto a=beta*sign-half,b=beta*sign+half;
    const auto x=radius*std::sin(a),y=radius*std::cos(a);
    const auto u=radius*std::sin(b),v=radius*std::cos(b);
    const auto arc=s.add_arc(0,0,u.v,v.v,x.v,y.v);
    const auto dx=offset*std::sin(sign*beta),dy=offset*std::cos(beta);
    const auto x1=x-dx,y1=y-dy,u1=u-dx,v1=v-dy;
    static_cast<void>(s.add_segment(x.v,y.v,x1.v,y1.v));
    static_cast<void>(s.add_segment(x1.v,y1.v,u1.v,v1.v));
    static_cast<void>(s.add_segment(u1.v,v1.v,u.v,v.v));
    s.set_point_fixed(s.arcs.front().center_point_id,true);
    const auto first=s.segments[0],last=s.segments[2];
    drive(m,s.create_arc_radius_dimension(arc),radius);
    coordinate(m,first.first_point_id,"sketch_axis:y",x);
    coordinate(m,last.second_point_id,"sketch_axis:y",u);
    coordinate(m,first.second_point_id,"sketch_axis:y",x1);
    coordinate(m,first.second_point_id,"sketch_axis:x",y1);
    coordinate(m,last.first_point_id,"sketch_axis:y",u1);
    coordinate(m,last.first_point_id,"sketch_axis:x",v1);
    roller_axis(m,{x1*2-u1,y1*2-v1},{u1*2-x1,v1*2-y1});
}

void add_mount_rounds(Part& part,document::FamilyTable& table,const Series& series) {
    if(series.folder=="03-NEEDLE")return;
    const auto suffix=series.closure.empty()?std::string{}:"-"+series.closure;
    const auto example=std::find_if(table.instances.begin(),table.instances.end(),
        [&](const auto& row){return row.name==series.example+suffix;});
    require(example!=table.instances.end()&&!table.bindings.contains("R"),"Expected unrounded bearing family");
    const double bore=std::stod(example->values.at(table.columns.at(0)))*.5;
    const double outside=std::stod(example->values.at(table.columns.at(1)))*.5;

    // Select the actual four mounting circles on the ring Body. Its completed
    // output preserves semantic references even for shields in the same Body.
    workspace::Workspace live;
    live.add_part(part);
    calculate(live,part.document_id);
    const auto& base=part.body_history.bodies().front();
    const auto& session=live.open_part(part.document_id)->session;
    const auto* body=workspace::calculated_operation_output(session,base.entries.back().id);
    require(body&&!body->kernel_shape.empty(),"Missing bearing rings");
    BRep_Builder builder;
    BRepTools_ShapeSet archive(builder);
    std::istringstream input(body->kernel_shape.get());
    archive.Read(input);
    std::vector<kernel::EdgeReference> picks;
    constexpr double tol=1.e-6;
    for(const auto& item:body->kernel_edges) {
        TopoDS_Shape shape;
        std::istringstream locator(item.locator);
        archive.Read(shape,locator);
        const BRepAdaptor_Curve curve(TopoDS::Edge(shape));
        if(curve.GetType()!=GeomAbs_Circle)continue;
        const auto c=curve.Circle();
        if(std::hypot(c.Location().Y(),c.Location().Z())>tol||
           std::abs(std::abs(c.Axis().Direction().X())-1)>tol)continue;
        if(std::abs(c.Radius()-bore)<tol||std::abs(c.Radius()-outside)<tol)
            picks.push_back(item.reference);
    }
    require(picks.size()==4,"Expected four mounting edges for "+series.stem);
    auto f=Part::create_fillet_container({picks.front()});
    for(std::size_t i=1;i<picks.size();++i) {
        f.edge_treatment.routes.push_back({picks[i]});
        f.edge_treatment.route_end_faces.emplace_back();
    }
    f.name="Ring edge rounds";
    f.edge_treatment.calculation_method=document::EdgeTreatmentParameters::CalculationMethod::Zima;
    f.edge_treatment.primary_size=std::stod(example->values.at("R"));
    const auto active=part.body_history.active_body_id();
    part.body_history.activate(base.scope.id);
    part.insert_history_entry(document::PartHistoryKind::Feature,f.id);
    part.history.push_back(f);
    part.body_history.activate(active);
    part.synchronize_dimension_identifiers();
    table.columns.push_back("R");
    table.bindings["R"]={"dimension",f.id,"parameter:primary"};
}

void build(const fs::path& out,const Json& rows,const Series& series) {
    auto names=series.names;
    if(!series.closure.empty())for(auto& [key,v]:names)v+=" "+series.closure;
    Model m(out.stem().string(),series.standard,names);
    const auto dims=inputs(m,rows,series);
    const auto r=dims[0]*.5,R=dims[1]*.5,w=dims[2],h=R-r,p=(r+R)*.5,b=w*.5;
    const auto type=series.example;
    // Keep tangent solids independent of ring Booleans and their topology.
    const auto rolling=[&]{static_cast<void>(m.part.body_history.create_body("Rolling elements"));};
    if(type=="NU205"||type=="K25×30×17") {
        const bool needle=type!="NU205";
        m.add(needle?"Cage rims":"Rings",Plane::XY,0);
        if(needle) {
            for(int sign:{-1,1})ring(m,w*(sign*.43),b*sign,r+h*.12,R-h*.12);
        } else {
            ring(m,-b,b,r,p-h*.255);
            const auto lip=p+h*.14,race=p+h*.255,x=w*.35;
            polygon(m,{{-b,lip},{-x,lip},{-x,race},{x,race},{x,lip},{b,lip},{b,R},{-b,R}});
        }
        m.axis(0,360);
        if(!needle)rolling();
        auto& f=m.add("Roller",Plane::YZ,0);
        const auto half=w*(needle?.42:.335);
        f.feature.symmetric=true;
        f.feature.sides[0].length=half.v;
        m.drive("side0_length",half.expr);
        circle(m,p,h*(needle?.5:.255),true);
    } else if(type=="30205") {
        m.add("Cup and cone",Plane::XY,0);
        const auto l=b-dims[3],u=dims[4]-b;
        auto inner=[&](Dim x){return p+x*.13-h*.25;};
        auto outer=[&](Dim x){return p+x*.21+h*.25;};
        const auto shoulder=w*.32;
        polygon(m,{{l,r},{b,r},{b,p},{shoulder,p},{shoulder,inner(shoulder)},{l,inner(l)}});
        polygon(m,{{-b,outer(-b)},{u,outer(u)},{u,R},{-b,R}});
        m.axis(0,360);
        rolling();
        m.add("Tapered roller",Plane::XY,0);
        const auto a=w*.235;
        // The bisector is equidistant from both races along their normals.
        const double i=std::hypot(1.,.13),o=std::hypot(1.,.21);
        auto axis=[&](Dim x){return (inner(x)*o+outer(x)*i)*(1./(i+o));};
        polygon(m,{{-a,axis(-a)},{a,axis(a)},{a,outer(a)},{-a,outer(-a)}});
        roller_axis(m,{-b,axis(-b)},{b,axis(b)});
    } else if(type=="22206") {
        m.add("Inner ring",Plane::XY,0);
        const auto y=(p-h*.24)*(1./std::cos(barrel_angle));
        const auto end=y-b*std::tan(barrel_angle);
        polygon(m,{{-b,r},{b,r},{b,end},{0,y},{-b,end}});
        m.axis(0,360);
        m.add("Outer ring",Plane::XY,0);
        auto& s=m.sketch();
        const auto radius=p+h*.24;
        const double edge=std::sqrt(radius.v*radius.v-b.v*b.v);
        const auto arc=s.add_arc(0,0,b.v,edge,-b.v,edge);
        static_cast<void>(s.add_segment(-b.v,edge,-b.v,R.v));
        static_cast<void>(s.add_segment(-b.v,R.v,b.v,R.v));
        static_cast<void>(s.add_segment(b.v,R.v,b.v,edge));
        const auto left=s.segments.front(),right=s.segments.back();
        s.set_point_fixed(s.arcs.front().center_point_id,true);
        drive(m,s.create_arc_radius_dimension(arc),radius);
        coordinate(m,left.first_point_id,"sketch_axis:y",-b);
        coordinate(m,right.second_point_id,"sketch_axis:y",b);
        coordinate(m,left.second_point_id,"sketch_axis:y",-b);
        coordinate(m,left.second_point_id,"sketch_axis:x",R);
        coordinate(m,right.first_point_id,"sketch_axis:y",b);
        coordinate(m,right.first_point_id,"sketch_axis:x",R);
        m.axis(0,360);
        rolling();
        m.add("Left barrel",Plane::XY,0);
        barrel(m,p,h,-1);
        pattern(m,series.count);
        m.add("Right barrel",Plane::XY,0);
        barrel(m,p,h,1);
    } else {
        const bool axial=series.example=="51105";
        const auto q=axial?w*.28:h*.29;
        m.add("Rings",Plane::XY,0);
        if(axial) {
            ring(m,-b,-q*.65,r,R-h*.025);
            ring(m,q*.65,b,r+h*.025,R);
        } else {
            ring(m,-b,b,r,p-q*.45);
            ring(m,-b,b,p+q*.45,R);
        }
        m.axis(0,360);
        m.add("Raceways",Plane::XY,0).combine_mode=document::CombineMode::Subtract;
        raceways(m,p,q,axial);
        m.axis(0,360);
        if(!series.closure.empty()) {
            const bool shield=series.closure=="2Z";
            if(!shield) {
                const auto seals=m.part.body_history.create_body("Seals");
                m.part.appearance.bodies[seals].color="#191B1E";
            }
            m.add(shield?"Shields":"Seals",Plane::XY,0);
            const auto low=p-q*(shield?.34:.44),high=p+q*.44;
            for(int sign:{-1,1}) {
                const auto x=w*(.47*sign),t=w*(sign*(shield?.025:.065));
                if(shield)ring(m,x-t,x,low,high);
                else polygon(m,{{x-t,low},{x,low},{x-t*.35,p},{x,high},{x-t,high}});
            }
            m.axis(0,360);
        }
        rolling();
        ball(m,p,q,axial);
    }
    pattern(m,series.count);
    m.part.relations=m.program.str();
    add_mount_rounds(m.part,m.table,series);
    m.save(out);
}

// Probe the analytic race contacts on the regenerated solids, including every
// patterned copy. The needle set runs directly on the shaft and housing.
void verify_contacts(const TopoDS_Shape& shape,const Part& part,const Series& series,
                     double r,double R,double w) {
    constexpr double tol=2.e-6;
    const auto p=(R+r)*.5,h=R-r;
    const bool needle=series.folder=="03-NEEDLE";
    const bool thrust=series.example=="51105";
    if(series.folder=="01-BALL") {
        bool found=false,sealed=false;
        for(const auto& f:part.history) {
            if(f.name=="Seals") {
                sealed=true;
                const auto* body=part.body_history.owner(f.id);
                require(body&&part.appearance.bodies.at(body->scope.id).color=="#191B1E","Wrong seal color");
            }
            if(f.name!="Ball")continue;
            for(const auto& s:part.sketches)if(s.owner_container_id==f.id)
                for(const auto& line:s.segments)if(line.id==f.feature.axis_segment_id) {
                    const auto *a=s.find_point(line.first_point_id),*b=s.find_point(line.second_point_id);
                    found=a&&b&&(thrust?(std::abs(a->x)<tol&&std::abs(b->x)<tol):
                                        (std::abs(a->y-p)<tol&&std::abs(b->y-p)<tol));
                }
        }
        require(found,"Wrong ball revolution axis");
        require(sealed==(series.closure=="2RS"),"Wrong bearing seal type");
    }
    struct Contact { gp_Pnt point; int races{},elements{}; };
    std::vector<Contact> contacts;
    for(int i=0;i<series.count;++i) {
        const double a=2*std::acos(-1.)*i/series.count;
        auto add=[&](double x,double y){contacts.push_back({gp_Pnt(x,y*std::cos(a),y*std::sin(a))});};
        for(int side:{-1,1}) {
            if(needle)add(0,side<0?r:R);
            else if(thrust)add(side*.28*w,p);
            else if(series.example=="22206") {
                const auto radius=p+side*.24*h;
                for(int row:{-1,1})add(row*radius*std::sin(barrel_angle),radius*std::cos(barrel_angle));
            } else {
                const auto q=h*(series.example=="NU205"?.255:series.example=="30205"?.25:.29);
                add(0,p+side*q);
            }
        }
    }
    for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next()) {
        const auto& solid=it.Current();
        Bnd_Box box;
        BRepBndLib::AddOptimal(solid,box,false,false);
        box.Enlarge(tol);
        // A circumferential race spans the shaft axis in both transverse directions.
        const bool ring=box.CornerMin().Y()<0&&box.CornerMax().Y()>0
                     &&box.CornerMin().Z()<0&&box.CornerMax().Z()>0;
        BRepClass3d_SolidClassifier classifier(solid);
        for(auto& c:contacts)if(!box.IsOut(c.point)) {
            classifier.Perform(c.point,tol);
            require(classifier.State()!=TopAbs_IN,"Rolling element interference at a contact point");
            if(classifier.State()==TopAbs_ON)++(ring?c.races:c.elements);
        }
    }
    for(const auto& c:contacts)require(c.races==(needle?0:1)&&c.elements==1,
        series.example+" missing contact at "+std::to_string(c.point.X())+","+std::to_string(c.point.Y())+
        ","+std::to_string(c.point.Z())+" on "+std::to_string(c.races)+" races and "+
        std::to_string(c.elements)+" rolling elements");
}

std::array<double,6> verify_mount(const kernel::BodyResult& packet,const Series& series,const Json& row,
                                  const Part& part) {
    const auto size=[&](int i){return std::stod(row.at(i).get<std::string>());};
    const auto same=[](double a,double b){return std::abs(a-b)<1.e-5;};
    const bool needle=series.folder=="03-NEEDLE";
    const bool taper=series.folder=="04-TAPERED";
    const auto shape=kernel::read_calculated_body_shape(packet);
    require(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid bearing shape");
    int count=0;
    for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++count;
    require(count==2+series.count*(series.example=="22206"?2:1)+(series.closure.empty()?0:2),
            "Wrong bearing solid count");
    verify_contacts(shape,part,series,size(1)*.5,size(2)*.5,size(3));
    const auto round=needle?0.:std::stod(row.back().get<std::string>());
    const double b=.5*size(3);
    const bool axial=series.example=="51105";
    const auto gap=.28*.65*size(3);
    const std::array<double,4> endX{
        taper?b-size(4):-b,axial?-gap:b,axial?gap:-b,taper?size(5)-b:b
    };
    std::array<bool,4> corners{};
    bool inner=false,outer=false;
    for(TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        const BRepAdaptor_Surface surface(TopoDS::Face(it.Current()));
        if(!needle&&surface.GetType()==GeomAbs_Torus) {
            const auto t=surface.Torus();
            const auto c=t.Location();
            if(!same(std::abs(t.Axis().Direction().X()),1)||!same(std::hypot(c.Y(),c.Z()),0)||
               !same(t.MinorRadius(),round))continue;
            for(int i=0;i<4;++i) {
                const double major=i<2?.5*size(1)+round:.5*size(2)-round;
                if(same(t.MajorRadius(),major)&&same(c.X(),endX[i]+(i%2?-round:round)))
                    corners[i]=true;
            }
        }
        if(surface.GetType()!=GeomAbs_Cylinder)continue;
        const auto cylinder=surface.Cylinder();
        if(!same(std::abs(cylinder.Axis().Direction().X()),1))continue;
        const auto a=cylinder.Location();
        const auto offset=std::hypot(a.Y(),a.Z()),radius=cylinder.Radius();
        if(needle) {
            if(same(2*(offset-radius),size(1))&&same(2*(offset+radius),size(2)))inner=outer=true;
        } else if(same(offset,0)) {
            const bool bore=same(radius*2,size(1)),outside=same(radius*2,size(2));
            if(!bore&&!outside)continue;
            const auto first=bore?0:2;
            Bnd_Box bounds;
            BRepBndLib::AddOptimal(it.Current(),bounds,false,false);
            require(same(bounds.CornerMin().X(),endX[first]+round)&&
                    same(bounds.CornerMax().X(),endX[first+1]-round),"Wrong bearing seat length");
            inner|=bore;
            outer|=outside;
        }
    }
    require(inner&&outer,"Wrong bearing race diameters");
    require(needle||std::all_of(corners.begin(),corners.end(),[](bool found){return found;}),
            row[0].get<std::string>()+" missing mounting corner");
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(shape,bounds,false,false);
    std::array<double,6> box;
    bounds.Get(box[0],box[1],box[2],box[3],box[4],box[5]);
    return box;
}

void catalogue(const fs::path& root,bool verify,const std::string& type) {
    std::ifstream file("tools/data/remaining-tables.json");
    const auto data=Json::parse(file);
    int checked=0;
    for(const auto& series:types) {
        if(!type.empty()&&type!=series.folder&&type!=series.example+series.closure)continue;
        for(const auto& page:data.at("pages")) {
            if(page.at("path")!="09-BEARINGS/02-ROLLING/"+series.folder)continue;
            const auto& block=series.example=="51105"?page.at("sections").at(0):page;
            const auto& rows=block.at("rows");
            if(series.folder!="03-NEEDLE")
                require(block.at("headers").back()=="br_mm_R"&&rows.front().size()==block.at("headers").size(),
                        "Missing mounting radius for "+series.stem);
            const auto out=root/series.folder/(series.stem+"-generated.prtz");
            if(!verify)build(out,rows,series);
            auto part=Part::load(out);
            require(part.name==out.stem().string(),"Bearing generic name does not match the file");
            const auto id=part.document_id;
            workspace::Workspace live;
            live.add_part(part);
            calculate(live,id);
            require(document::parse_family_table(part.family_table).instances.size()==rows.size(),"Missing Family rows");
            for(const auto& row:rows) {
                const auto name=row[0].get<std::string>()+(series.closure.empty()?"":"-"+series.closure);
                const auto code=workspace::open_family_instance(live,engine,id,name,false);
                const auto& session=live.open_part(code)->session;
                const auto& bodies=session.calculated_boundaries();
                const auto v=check_mass(session.document(),bodies);
                const auto box=verify_mount(bodies.back(),series,row,session.document());
                ++checked;
                const auto stock=session.document().user_parameters.at("stock");
                if(row.at(0)==series.example) {
                    const auto& base=live.open_part(id)->session;
                    const auto expected=check_mass(base.document(),base.calculated_boundaries());
                    require(pin_families::close(v,expected),"Default size mismatch");
                    std::cout<<Json{{"file",out.filename().string()},{"box",box},{"volume",v}}.dump()<<std::endl;
                }
                require(stock=="Ø"+row[1].get<std::string>()+"x"+row[2].get<std::string>()+"x"+row[3].get<std::string>()+(series.closure.empty()?"":" "+series.closure),"Stock mismatch");
                require(std::abs(box[3]-box[0]-std::stod(row[3].get<std::string>()))<1e-5&&
                        std::abs(box[4]*2-std::stod(row[2].get<std::string>()))<1e-5,"Bad dimensions");
            }
        }
    }
    require(checked>0,"Unknown bearing series");
    std::cerr<<checked<<" bearing sizes verified\n";
}
} // namespace bearings
