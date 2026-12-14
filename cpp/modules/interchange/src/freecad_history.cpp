#include "freecad_history.hpp"
#include <QSet>
#include <TopExp.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <TopoDS.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <NCollection_IndexedMap.hxx>
#include <sstream>
#include <zima/kernel/stable_id.hpp>
#include <gp_Quaternion.hxx>
#include <numbers>
#include <cmath>

namespace zima::interchange::recovery::fc {
namespace {
constexpr double degrees=180/std::numbers::pi;
Fields fields(const QXmlStreamReader& xml) {
    Fields result;
    for(const auto& a:xml.attributes())result.insert(a.name().toString(),a.value().toString());
    return result;
}
int integer(const Fields& f,const QString& key) {
    bool ok;
    auto i=f.value(key).toInt(&ok);
    require(ok);
    return i;
}
double number(const Fields& f,const QString& key) {
    bool ok;
    auto x=f.value(key).toDouble(&ok);
    require(ok && std::isfinite(x) && std::abs(x)<1e9);
    return x;
}
bool flag(const Fields& f,const QString& key,bool fallback) {
    if(!f.contains(key))return fallback;
    auto s=f.value(key);
    require(s=="1" || s=="0" || s=="true" || s=="false");
    return s=="1" || s=="true";
}
}

void readProperty(QXmlStreamReader& xml,Object& obj,const QString& name) {
    static const QSet<QString> wanted{"Label","Profile","ReferenceAxis","Placement","SideType",
        "Length","Length2","Angle","Reversed","Midplane","Type","MirrorPlane","Originals",
        "Axis","Occurrences","Constraints","Geometry","ExpressionEngine","AttachmentSupport",
        "Support","ExternalGeometry","ExternalGeo","Suppressed","TaperAngle","UseCustomVector","BaseFeature"};
    if(!wanted.contains(name) || !xml.readNextStartElement())return;
    obj.properties.insert(name,fields(xml));
    while(xml.readNextStartElement()) {
        if((name=="Geometry" || name=="ExternalGeo") && xml.name()==u"Geometry" && obj.geometry.size()+obj.external.size()<512) {
            Fields g;
            QString construction;
            while(xml.readNextStartElement()) {
                if(xml.name()==u"Construction") construction=xml.attributes().value("value").toString();
                else if(xml.name()!=u"GeoExtensions") {
                    if(!g.isEmpty())obj.supported=false;
                    g=fields(xml);
                    g.insert("kind",xml.name().toString());
                }
                xml.skipCurrentElement();
            }
            if(!construction.isEmpty()) g.insert("construction",construction);
            (name=="Geometry"?obj.geometry:obj.external).push_back(g);
            continue;
        }
        if(name=="Constraints" && xml.name()==u"Constrain" && obj.constraints.size()<512)
            obj.constraints.push_back(fields(xml));
        else if((xml.name()==u"Link" || xml.name()==u"Sub") && obj.links[name].size()<128) {
            const auto a=xml.attributes();
            if(name=="ExternalGeometry")obj.links["sub"].push_back(a.value("sub").toString());
            obj.links[name].push_back(a.value(a.hasAttribute("obj")?"obj":"value").toString());
        } else obj.supported=false;
        xml.skipCurrentElement();
    }
}

namespace {
struct Geometry {
    std::string id;
    std::array<std::string,4> points;
    bool round{},arc{};
};

// Create each FreeCAD record in isolation. Only an explicit incidence can
// merge two stored points, even when their coordinates happen to be equal.
Geometry addGeometry(Sketch& s,const Fields& f) {
    auto tmp=Sketch::create_default();
    bool construction=flag(f,"construction",false);
    auto kind=f.value("kind");
    Geometry g;
    if(kind=="LineSegment") {
        require(std::abs(number(f,"StartZ"))<1e-8 && std::abs(number(f,"EndZ"))<1e-8);
        g.id=tmp.add_segment(number(f,"StartX"),number(f,"StartY"),number(f,"EndX"),number(f,"EndY"),0,construction);
        const auto& line=tmp.segments.front();
        g.points[1]=line.first_point_id;g.points[2]=line.second_point_id;
        s.segments.push_back(line);
    } else {
        require((kind=="Circle" || kind=="ArcOfCircle") && std::abs(number(f,"CenterZ"))<1e-8 &&
            std::abs(number(f,"NormalX"))<1e-8 && std::abs(number(f,"NormalY"))<1e-8 &&
            std::abs(number(f,"NormalZ")-1)<1e-8);
        const auto x=number(f,"CenterX"),y=number(f,"CenterY"),r=number(f,"Radius");
        require(r>0);
        g.round=true;
        if(kind=="Circle") {
            g.id=tmp.add_circle(x,y,r,construction,0);
            g.points[3]=tmp.circles.front().center_point_id;
            s.circles.push_back(tmp.circles.front());
        } else {
            auto a=number(f,"StartAngle")+number(f,"AngleXU");
            auto b=number(f,"EndAngle")+number(f,"AngleXU");
            require(b>a && b-a<2*std::numbers::pi);
            g.id=tmp.add_arc(x,y,x+r*std::cos(a),y+r*std::sin(a),x+r*std::cos(b),y+r*std::sin(b),construction,0);
            const auto& arc=tmp.arcs.front();
            g.arc=true;
            g.points[1]=arc.start_point_id;g.points[2]=arc.end_point_id;g.points[3]=arc.center_point_id;
            s.arcs.push_back(arc);
        }
    }
    s.points.insert(s.points.end(),tmp.points.begin(),tmp.points.end());
    return g;
}

struct Constraint {
    int type,i,ip,j,jp,k,kp;
    const Fields& fields;
    explicit Constraint(const Fields& f):type(integer(f,"Type")),
        i(integer(f,"First")),ip(integer(f,"FirstPos")),j(integer(f,"Second")),jp(integer(f,"SecondPos")),
        k(integer(f,"Third")),kp(integer(f,"ThirdPos")),fields(f) {}
};
enum Kind { Coincident=1,Horizontal,Vertical,Parallel,Tangent,Distance,DistanceX,DistanceY,
    Angle,Perpendicular,Radius,Equal,OnCurve,Symmetric,Diameter=18 };
constexpr int unset=-2000;
std::string axis(int i) {
    require(i==-1 || i==-2);
    return i==-1?"sketch_axis:x":"sketch_axis:y";
}

struct Profile {
    Sketch s=Sketch::create_default();
    std::vector<Geometry> geometry;
    std::string point(int i,int p) const {
        require(p>0 && p<=3 && !geometry.at(i).points.at(p).empty());
        return geometry.at(i).points.at(p);
    }
    std::string curve(int i) const {
        if(i==-3 && !s.external_references.empty() && s.external_references.front().kind==ExternalReferenceKind::Edge)
            return s.external_references.front().id;
        return i<0?axis(i):geometry.at(i).id;
    }
    void join(const Constraint& c) {
        auto a=point(c.i,c.ip),b=point(c.j,c.jp);
        if(a==b)return;
        auto p=s.find_point(a),q=s.find_point(b);
        require(p && q && std::hypot(p->x-q->x,p->y-q->y)<1e-7);
        (void)s.merge_points(a,b);
        for(auto& g:geometry)for(auto& id:g.points)if(id==b)id=a;
    }
    SketchDimension dimension(const Constraint& c) const {
        using D=DimensionKind;
        const auto [type,i,ip,j,jp,k,kp,f]=c;
        if(type==Diameter || type==Radius) {
            const bool arc=geometry.at(i).arc;
            if(type==Radius)return arc?s.create_arc_radius_dimension(curve(i)):s.create_circle_radius_dimension(curve(i));
            return arc?s.create_arc_diameter_dimension(curve(i)):s.create_circle_diameter_dimension(curve(i));
        }
        if(type==Angle) {
            if(j==unset)return s.create_segment_dimension(curve(i),D::Angle);
            return s.create_line_pair_dimension(curve(i),curve(j),D::AngleBetween);
        }
        const auto d=type==DistanceX?D::DistanceX:type==DistanceY?D::DistanceY:D::Distance;
        if(j==unset && !ip)return s.create_segment_dimension(curve(i),d);
        if((j==unset || (j==-1 && jp==1)) && type!=Distance)
            return s.create_axis_dimension(point(i,ip),axis(type==DistanceX?-2:-1));
        if(i==-1 && ip==1 && type!=Distance)
            return s.create_axis_dimension(point(j,jp),axis(type==DistanceX?-2:-1));
        if(!jp && type==Distance)return s.create_point_line_dimension(point(i,ip),curve(j));
        return s.create_point_dimension(point(i,ip),point(j,jp),d);
    }
    void apply(const Constraint& c) {
        using K=ConstraintKind;
        const auto [type,i,ip,j,jp,k,kp,f]=c;
        if(k!=unset && type!=Symmetric)require(false);
        switch(type) {
        case Coincident:
            if(j==-3 && jp==1 && !s.external_references.empty() && s.external_references.front().kind==ExternalReferenceKind::Point)
                (void)s.add_point_reference_constraint(point(i,ip),s.external_references.front().id);
            else if(j==-1 && jp==1)(void)s.add_point_reference_constraint(point(i,ip),"sketch_origin");
            else if(i==-1 && ip==1)(void)s.add_point_reference_constraint(point(j,jp),"sketch_origin");
            else require(i>=0 && j>=0 && point(i,ip)==point(j,jp));
            break;
        case Horizontal: case Vertical: {
            auto kind=type==Horizontal?K::Horizontal:K::Vertical;
            if(ip)(void)s.add_point_pair_constraint(point(i,ip),point(j,jp),kind);
            else (void)s.add_segment_constraint(curve(i),kind);
            break;
        }
        case Parallel: case Perpendicular: case Equal:
            if(type==Perpendicular && i>=0 && j>=0 && (geometry.at(i).arc || geometry.at(j).arc)) {
                // A perpendicular line through an arc endpoint is a radius.
                const auto arc=geometry.at(i).arc?i:j,line=arc==i?j:i;
                require(!geometry.at(line).round &&
                    (point(arc,1)==point(line,1) || point(arc,1)==point(line,2) ||
                     point(arc,2)==point(line,1) || point(arc,2)==point(line,2)));
                (void)s.add_point_on_line_constraint(point(arc,3),curve(line));
            } else if(type==Equal && geometry.at(i).round)(void)s.add_equal_radius_constraint(curve(i),curve(j));
            else (void)s.add_segment_pair_constraint(curve(i),curve(j),
                type==Parallel?K::Parallel:type==Perpendicular?K::Perpendicular:K::EqualLength);
            break;
        case OnCurve:
            if(j>=0 && geometry.at(j).round)(void)s.add_point_on_circle_constraint(point(i,ip),curve(j));
            else (void)s.add_point_on_line_constraint(point(i,ip),curve(j));
            break;
        case Symmetric:
            require(!kp);
            (void)s.add_symmetric_constraint(point(i,ip),point(j,jp),curve(k));
            break;
        case Tangent:
            require(ip && jp && point(i,ip)==point(j,jp));
            (void)s.add_tangent_constraint(curve(i),curve(j),point(i,ip));
            break;
        case Distance: case DistanceX: case DistanceY: case Angle: case Radius: case Diameter: {
            auto d=dimension(c);
            const auto v=number(f,"Value")*(type==Angle?degrees:1.);
            if(d.kind==DimensionKind::AngleBetween && std::abs(std::abs(v)+d.value-180.)<1e-7) {
                d.value=std::abs(v);
                d.angle_sector=1;
            }
            require(std::abs(std::abs(v)-std::abs(d.value))<1e-7);
            d.driving=flag(f,"IsDriving",true);
            s.dimensions.push_back(std::move(d));
            break;
        }
        default:require(false);
        }
    }
};
// A FreeCAD subelement number is meaningful only in its own saved snapshot.
// Confirm the projection against ExternalGeo and identify a unique native
// source at that boundary. Only native semantic references survive the import.
std::optional<SketchExternalReference> external(const Object& obj,const QString& previous,
        const TopoDS_Shape& saved,const kernel::BodyResult& native,const std::string& document) {
    if(saved.IsNull() || obj.links.value("ExternalGeometry")!=QStringList{previous} ||
        obj.external.size()!=3 || !native.kernel_placements.empty())return {};
    auto sub=obj.links.value("sub").value(0);
    const bool vertex=sub.startsWith("Vertex");
    if(!vertex && !sub.startsWith("Edge"))return {};
    const int n=sub.mid(vertex?6:4).toInt();
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> elements;
    TopExp::MapShapes(saved,vertex?TopAbs_VERTEX:TopAbs_EDGE,elements);
    if(n<1 || n>elements.Extent())return {};
    const auto& g=obj.external[2];
    const auto f=obj.properties.value("Placement");
    const auto transform=gp_Quaternion(number(f,"Q0"),number(f,"Q1"),number(f,"Q2"),number(f,"Q3")).Inverted();
    auto project=[&](gp_Pnt p) {
        const auto v=transform*gp_Vec(gp_Pnt(number(f,"Px"),number(f,"Py"),number(f,"Pz")),p);
        return std::array<double,2>{v.X(),v.Y()};
    };
    auto agrees=[&](const std::array<double,2>& p,const QString& prefix) {
        return std::hypot(p[0]-number(g,prefix+"X"),p[1]-number(g,prefix+"Y"))<1e-7;
    };
    auto ref=Sketch::create_external_reference(vertex?ExternalReferenceKind::Point:ExternalReferenceKind::Edge);
    ref.source_document_id=document;
    if(vertex && g.value("kind")=="GeomPoint") {
        auto p=BRep_Tool::Pnt(TopoDS::Vertex(elements(n)));
        if(!agrees(project(p),"")) return {};
        for(const auto& item:native.mesh.original_references.points) {
            const auto v=item.position;
            if(p.Distance(gp_Pnt(v.x,v.y,v.z))>1e-7)continue;
            if(!ref.source_owner_id.empty() || !item.reference.valid() || !item.reference.instance_path.empty())return {};
            ref.source_owner_id=item.reference.owner_id;
            ref.source_semantic_key=item.reference.semantic_key;
        }
        ref.cached_points={project(p)};
    } else if(!vertex && g.value("kind")=="LineSegment") {
        BRepAdaptor_Curve source(TopoDS::Edge(elements(n)));
        if(source.GetType()!=GeomAbs_Line)return {};
        auto a=source.Value(source.FirstParameter()),b=source.Value(source.LastParameter());
        if(!agrees(project(a),"Start") || !agrees(project(b),"End"))std::swap(a,b);
        if(!agrees(project(a),"Start") || !agrees(project(b),"End"))return {};
        BRepTools_ShapeSet set(false);
        std::istringstream input(native.kernel_shape.get());
        set.Read(input);
        for(const auto& binding:native.kernel_edges) {
            TopoDS_Shape shape;
            std::istringstream address(binding.locator);
            set.Read(shape,address);
            if(shape.IsNull() || shape.ShapeType()!=TopAbs_EDGE)continue;
            BRepAdaptor_Curve curve(TopoDS::Edge(shape));
            if(curve.GetType()!=GeomAbs_Line)continue;
            auto p=curve.Value(curve.FirstParameter()),q=curve.Value(curve.LastParameter());
            if(p.Distance(a)>1e-7)std::swap(p,q);
            if(p.Distance(a)>1e-7 || q.Distance(b)>1e-7)continue;
            if(!ref.source_owner_id.empty() || !binding.reference.valid() || !binding.reference.instance_path.empty())return {};
            ref.body_edge=true;
            ref.source_owner_id=binding.reference.owner_id;
            ref.source_semantic_key=binding.reference.semantic_key;
        }
        ref.cached_points={project(a),project(b)};
    }
    if(ref.source_owner_id.empty())return {};
    return ref;
}

Sketch sketch(const Object& obj,HistoryRecovery& report,std::optional<SketchExternalReference> ref) {
    require(obj.type=="Sketcher::SketchObject" && obj.supported && !obj.geometry.empty() &&
        integer(obj.properties.value("Geometry"),"count")==obj.geometry.size() &&
        (!obj.properties.contains("Constraints") || integer(obj.properties.value("Constraints"),"count")==obj.constraints.size()));
    Profile p;
    p.s.name=obj.label();
    for(const auto& g:obj.geometry)p.geometry.push_back(addGeometry(p.s,g));
    for(auto& f:obj.constraints) {
        const Constraint c(f);
        if(flag(f,"IsActive",true) && c.i>=0 && c.j>=0 &&
            (c.type==Coincident || (c.type==Tangent && c.ip && c.jp)))p.join(c);
    }
    const auto original=p.s.points;
    if(ref)p.s.add_external_reference(std::move(*ref));
    int index=0;
    for(const auto& f:obj.constraints) {
        ++index;
        const auto key=obj.name.toStdString()+".Constraints["+std::to_string(index-1)+"]";
        try {
            const Constraint c(f);
            require(flag(f,"IsActive",true));
            p.apply(c);
            ++report.relations;
        } catch(const std::logic_error&) {
            report.skipped.push_back(key);
        }
    }
    auto solved=p.s.solve();
    require(solved.status==SolveStatus::Solved || solved.status==SolveStatus::UnderConstrained);
    for(const auto& q:original) {
        auto after=p.s.find_point(q.id);
        require(after && std::hypot(q.x-after->x,q.y-after->y)<=1e-7);
    }
    return std::move(p.s);
}

Placement placement(const Object& obj) {
    const auto f=obj.properties.value("Placement");
    if(f.isEmpty())return {};
    Placement p;
    p.x=number(f,"Px");p.y=number(f,"Py");p.z=number(f,"Pz");
    gp_Quaternion q(number(f,"Q0"),number(f,"Q1"),number(f,"Q2"),number(f,"Q3"));
    require(std::abs(q.Norm()-1)<1e-9);
    double x,y,z;
    q.GetEulerAngles(gp_Extrinsic_XYZ,x,y,z);
    p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=x*degrees;
    p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=y*degrees;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=z*degrees;
    return p;
}

HistoryContainer profile(const Object& o,const Object& src,Sketch& s) {
    const bool reversed=o.value("Reversed")=="true";
    const auto side=o.value("SideType");
    require((side.isEmpty() || side=="0" || side=="2") && o.value("UseCustomVector")!="true" &&
        (!o.properties.contains("TaperAngle") || number(o.properties.value("TaperAngle"),"value")==0));
    const bool symmetric=side=="2" || o.value("Midplane")=="true";
    const bool pocket=o.type=="PartDesign::Pocket";
    if(pocket || o.type=="PartDesign::Pad") {
        auto c=PartDocument::create_extrusion_container(s.id);
        auto& e=c.extrusion;
        if(pocket)c.combine_mode=CombineMode::Subtract;
        if(reversed!=pocket)e.direction=ExtrusionDirection::Reverse;
        if(symmetric)e.extent_mode=ProfileExtentMode::Symmetric;
        if(pocket && o.value("Type")=="1") {
            require(!symmetric);
            e.extent=ExtrusionExtent::ThroughAll;
            e.end_condition_forward=EndCondition::ThroughAll;
        } else {
            require(o.value("Type")=="0" || o.value("Type").isEmpty());
            e.height=e.length_forward=number(o.properties.value("Length"),"value")/(symmetric?2.:1.);
            require(e.length_forward>0);
        }
        return c;
    }
    require(o.type=="PartDesign::Revolution" || o.type=="PartDesign::Groove");
    auto c=PartDocument::create_revolution_container(s.id);
    if(o.type=="PartDesign::Groove")c.combine_mode=CombineMode::Subtract;
    auto& r=c.revolution;
    auto reference=o.value("ReferenceAxis");
    auto local=o.links.value("ReferenceAxis").value(0);
    const auto rot=src.properties.value("Placement");
    gp_Quaternion q;
    if(!rot.isEmpty())q=gp_Quaternion(number(rot,"Q0"),number(rot,"Q1"),number(rot,"Q2"),number(rot,"Q3"));
    if(reference!=src.name) {
        const auto p=placement(src);
        require(p.x==0 && p.y==0 && p.z==0);
        require(reference=="X_Axis" || reference=="Y_Axis" || reference=="Z_Axis");
        auto v=q.Inverted()*gp_Vec(reference=="X_Axis",reference=="Y_Axis",reference=="Z_Axis");
        require(std::abs(v.Z())<1e-8);
        if(std::abs(v.X()-1)<1e-8)local="H_Axis";
        else if(std::abs(v.Y()-1)<1e-8)local="V_Axis";
        else require(false);
    }
    require(local=="V_Axis" || local=="H_Axis");
    const bool vertical=local=="V_Axis";
    r.axis_segment_id=s.add_segment(vertical?0:-1,vertical?-1:0,vertical?0:1,vertical?1:0,0,true,false,false);
    s.set_segment_centerline(r.axis_segment_id,true);
    auto line=s.segments.back();
    s.set_point_fixed(line.first_point_id,true);
    s.set_point_fixed(line.second_point_id,true);
    r.angle_degrees=number(o.properties.value("Angle"),"value")/(symmetric?2.:1.);
    require(r.angle_degrees>0 && r.angle_degrees<=360);
    if(symmetric)r.extent_mode=ProfileExtentMode::Symmetric;
    if(reversed)r.direction=ExtrusionDirection::Reverse;
    return c;
}

HistoryContainer copies(const Object& obj,const std::map<QString,std::string>& ids) {
    HistoryContainer c;
    c.id=kernel::make_stable_id();
    c.feature_id=c.id+":entity";
    c.feature_parent_id=c.id;
    c.container_origin=create_container_origin(c.id);
    c.feature_kind=FeatureKind::DerivedCopy;
    auto& d=c.derived_copy;
    auto originals=obj.links.value("Originals");
    require(originals.size()==1);
    d.source_ids={ids.at(originals.front())};
    d.reference.owner_id=c.id+":origin";
    if(obj.type=="PartDesign::Mirrored") {
        const auto ref=obj.value("MirrorPlane");
        require(ref=="XY_Plane" || ref=="XZ_Plane" || ref=="YZ_Plane");
        d.reference.semantic_key="origin:plane:"+ref.left(2).toLower().toStdString();
    } else {
        const auto ref=obj.value("Axis");
        require(ref=="X_Axis" || ref=="Y_Axis" || ref=="Z_Axis");
        d.reference.semantic_key="origin:axis:"+ref.left(1).toLower().toStdString();
        auto& pattern=d.pattern.emplace();
        pattern.circular=true;
        pattern.count=integer(obj.properties.value("Occurrences"),"value");
        require(pattern.count>=2 && pattern.count<=128 &&
            std::abs(number(obj.properties.value("Angle"),"value")-360)<1e-8);
        pattern.full_circle=true;
        pattern.angle_degrees=360./pattern.count;
    }
    PartDocument::resolve_copy_reference(d,c.id,c.placement,{});
    return c;
}
}

void reconstruct(Candidate& next,const Object& body,const Objects& objects,
        const std::function<TopoDS_Shape(const Object&)>& snapshot) {
    require(body.supported && !body.group.empty() && body.group.size()<=128 && body.tip==body.group.back());
    std::map<QString,std::string> ids;
    QSet<QString> sketches;
    TopoDS_Shape lastShape;
    QString previous;
    for(const auto& name:body.group) {
        const auto& o=objects.constFind(name).value();
        require(o.supported && o.value("Suppressed")!="true");
        if(o.type=="Sketcher::SketchObject") {sketches.insert(name);continue;}
        if(o.type=="Part::DatumPlane") {
            next.report.skipped.push_back(name.toStdString()+".Attachment");
            continue;
        }
        HistoryContainer c;
        std::optional<Sketch> s;
        if(o.type=="PartDesign::Mirrored" || o.type=="PartDesign::PolarPattern") {
            c=copies(o,ids);
            const auto* previous=next.doc.find_container(c.derived_copy.source_ids.front());
            require(previous!=nullptr);
            c.combine_mode=previous->combine_mode;
            c.derived_copy.subtract_source=c.combine_mode==CombineMode::Subtract;
        } else {
            auto source=o.value("Profile");
            require(sketches.remove(source));
            const auto& src=objects.constFind(source).value();
            std::optional<SketchExternalReference> ref;
            if(!previous.isEmpty() && src.links.contains("ExternalGeometry"))
                ref=external(src,previous,lastShape,next.current(),next.doc.document_id);
            s=sketch(src,next.report,std::move(ref));
            c=profile(o,src,*s);
            c.placement=placement(src);
            for(const auto& key:{"AttachmentSupport","Support"})
                for(const auto& link:src.links.value(key))
                    if(link!="Origin" && !link.endsWith("_Plane"))
                        next.report.skipped.push_back(source.toStdString()+"."+key);
        }
        ids.emplace(name,c.id);
        c.name=o.label();
        next.append(std::move(c),std::move(s));
        if(name!=body.tip) {
            previous=name;
            lastShape=snapshot(o);
            next.verify(lastShape);
        }
    }
    require(sketches.empty());
}
}
