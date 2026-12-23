#include <zima/workspace/assembly_weld.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/inertia.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Builder.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pln.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Circ.hxx>
#include <numbers>
#include <cmath>

namespace zima::workspace {
namespace {
using namespace assembly;
using kernel::Vec3;
constexpr double tol=1e-7;
[[noreturn]] void reject(const char* message){throw WeldCalculationError(message);}
constexpr auto missing="Select one planar face on each of two different parts.";
constexpr auto bad_route="The faces do not define a single straight weld path.";
constexpr auto bad_fit="The weld does not fit the selected faces.";
constexpr auto invalid="Invalid weld solid.";
Vec3 vec(gp_XYZ p){return {p.X(),p.Y(),p.Z()};}
gp_Pnt point(Vec3 v){return {v.x,v.y,v.z};}
gp_Vec axis(Vec3 v){return {v.x,v.y,v.z};}
gp_Trsf placement(const ComponentPlacement& p) {
    const auto r=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
    gp_Trsf result;
    result.SetValues(r[0],r[1],r[2],p.x,r[3],r[4],r[5],p.y,r[6],r[7],r[8],p.z);
    return result;
}
struct Support {
    TopoDS_Shape body;
    TopoDS_Face face;
    gp_Vec normal;
    gp_Pnt origin;
    gp_Trsf transform;
    double radius{};
    gp_Vec direction;
};
Support resolve(const AssemblyDocument& doc,const WeldFace& ref) {
    const auto* part=doc.find_occurrence(ref.occurrence);
    if(!part||part->source_document_id!=ref.document||part->source_missing||!part->placement_valid||
       is_skeleton(*part)||part->source_kind!=ComponentSourceKind::Part||
       !part->calculated_source->calculation_errors.empty())reject(missing);
    kernel::CalculatedBodyTopology native;
    try {
        native=kernel::read_calculated_body_topology(part->calculated_source.get(),
            {kernel::FaceReference{ref.owner,ref.key,{}}});
    } catch(const std::exception&){reject(missing);}
    if(native.referenced_shapes.size()!=1||native.referenced_shapes[0].size()!=1)reject(missing);
    const auto loc=TopLoc_Location(placement(part->placement));
    // A reference identifies a subshape, but material side follows the
    // oriented occurrence in the final solid, including reversed shells.
    TopoDS_Face face;
    for(TopExp_Explorer it(native.shape,TopAbs_FACE);it.More();it.Next()) {
        if(!it.Current().IsSame(native.referenced_shapes[0][0]))continue;
        if(!face.IsNull())reject(missing);
        face=TopoDS::Face(it.Current().Moved(loc));
    }
    if(face.IsNull())reject(missing);
    BRepAdaptor_Surface surface(face);
    if(surface.GetType()==GeomAbs_Cylinder) {
        const auto cylinder=surface.Cylinder();
        const auto radial=gp_Vec(cylinder.Location(),surface.Value(0.,0.));
        gp_Pnt p;gp_Vec du,dv;
        surface.D1(0.,0.,p,du,dv);
        const auto sign=face.Orientation()==TopAbs_REVERSED?-1.:1.;
        if(du.Crossed(dv).Dot(radial)*sign<=0)reject(bad_fit);
        return {native.shape.Moved(loc),face,{},cylinder.Location(),placement(part->placement),
                cylinder.Radius(),gp_Vec(cylinder.Axis().Direction())};
    }
    if(surface.GetType()!=GeomAbs_Plane)reject(missing);
    gp_Pnt origin;gp_Vec du,dv;
    surface.D1(0.,0.,origin,du,dv);
    gp_Vec normal=du.Crossed(dv).Normalized();
    if(face.Orientation()==TopAbs_REVERSED)normal.Reverse();
    return {native.shape.Moved(loc),face,normal,origin,placement(part->placement)};
}
TopoDS_Shape common(const TopoDS_Shape& a,const TopoDS_Shape& b) {
    BRepAlgoAPI_Common both(a,b);
    if(!both.IsDone()||both.HasErrors())reject(invalid);
    return both.Shape();
}
double area(const TopoDS_Shape& s) {
    GProp_GProps props;BRepGProp::SurfaceProperties(s,props);return std::abs(props.Mass());
}
double volume(const TopoDS_Shape& s) {
    GProp_GProps props;BRepGProp::VolumeProperties(s,props,true);return std::abs(props.Mass());
}
struct Line {gp_Pnt a,b;};
std::vector<Line> lines(const TopoDS_Shape& s) {
    std::vector<Line> out;
    for(TopExp_Explorer it(s,TopAbs_EDGE);it.More();it.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
        if(c.GetType()!=GeomAbs_Line)reject(bad_route);
        out.push_back({c.Value(c.FirstParameter()),c.Value(c.LastParameter())});
    }
    return out;
}
// The root is a pair of finite generators, not the intersection of two
// untrimmed surfaces. Project along the plane normal (or the line of
// centres) and use only the common, uninterrupted axial interval.
WeldRoute flare_route(const Support& a,const Support& b,const WeldDefinition& d) {
    if(!b.radius||(a.radius>0)!=(d.kind==WeldDefinition::Kind::FlareV))
        reject("Select the specified flat or rounded faces in order.");
    auto t=b.direction;
    if(a.radius?a.direction.Crossed(t).Magnitude()>1e-10:std::abs(a.normal.Dot(t))>1e-10)
        reject("The rounded faces must have a common straight weld direction.");
    // Fix the seam direction to the first component's local frame.
    const auto local=t.Transformed(a.transform.Inverted());
    int major=1;
    for(int k=2;k<=3;++k)if(std::abs(local.Coord(k))>std::abs(local.Coord(major))+1e-10)major=k;
    if(local.Coord(major)<0)t.Reverse();
    const auto delta=gp_Vec(a.origin,b.origin);
    const auto normal=delta-t*delta.Dot(t);
    if(normal.Magnitude()<=tol)reject(bad_route);
    const auto u=a.radius?normal.Normalized():a.normal;
    const auto distance=normal.Dot(u);
    if(distance<a.radius+b.radius-tol)reject(bad_fit);
    auto v=t.Crossed(u).Normalized();
    const auto base=b.origin.Translated(-u*(distance-a.radius));
    const auto bounds=[&](const Support& s) {
        gp_Trsf local_frame;
        local_frame.SetTransformation(gp_Ax3(base,gp_Dir(t),gp_Dir(u)));
        Bnd_Box box;
        BRepBndLib::AddOptimal(s.face.Moved(TopLoc_Location(local_frame)),box,false,false);
        return box;
    };
    const auto left=bounds(a),right=bounds(b);
    const auto lo=std::max(left.CornerMin().Z(),right.CornerMin().Z());
    const auto hi=std::min(left.CornerMax().Z(),right.CornerMax().Z());
    const auto bottom=std::max(left.CornerMin().Y(),right.CornerMin().Y());
    const auto top=std::min(left.CornerMax().Y(),right.CornerMax().Y());
    if(hi-lo<=tol||top-bottom<=tol)reject(bad_route);
    // A cut end can stop short of the tangent. Find the first real hit
    // of its normal ray on the near branch of the round, without extending
    // the end face past its rim. 'depth' stores this radial offset.
    if(top<=tol)v.Reverse();
    const double y=std::max(bottom,-top)>tol?std::max(bottom,-top):0.;
    const auto sag=[&](double radius) {
        if(!radius)return 0.;
        if(y>=radius-tol)reject(bad_fit);
        return y*y/(radius+std::sqrt(radius*radius-y*y));
    };
    const auto root=base.Translated(v*y-u*sag(a.radius));
    const double gap=std::max(0.,distance-a.radius-b.radius)+sag(a.radius)+sag(b.radius);
    const auto range=[&](const Support& s,gp_Pnt p) {
        const auto line=BRepBuilderAPI_MakeEdge(p.Translated(t*(lo-1)),p.Translated(t*(hi+1))).Edge();
        std::vector<std::pair<double,double>> intervals;
        for(const auto& l:lines(common(line,s.face))) {
            const double x=gp_Vec(p,l.a).Dot(t),z=gp_Vec(p,l.b).Dot(t);
            intervals.emplace_back(std::min(x,z),std::max(x,z));
        }
        if(intervals.empty())reject(bad_route);
        std::sort(intervals.begin(),intervals.end());
        auto [start,end]=intervals.front();
        for(const auto& [x,z]:intervals) {
            if(x>end+tol)reject(bad_route);
            end=std::max(end,z);
        }
        return std::pair{start,end};
    };
    const auto ra=range(a,root),rb=range(b,root.Translated(u*gap));
    const double start=std::max(ra.first,rb.first),end=std::min(ra.second,rb.second);
    if(end-start<=tol)reject(bad_route);
    return {vec(root.Translated(t*start).XYZ()),vec(t.XYZ()),vec(u.XYZ()),vec(v.XYZ()),
            end-start,gap,y,{a.radius,b.radius}};
}
WeldRoute route(const Support& a,const Support& b,const WeldDefinition& d) {
    if(d.is_flare())return flare_route(a,b,d);
    if(a.radius||b.radius)reject(missing);
    auto u=a.normal,v=b.normal;
    if(d.is_spot()) {
        constexpr auto touch="Select opposite planar sheet faces in contact.";
        if(u.Dot(v)>0||u.Crossed(v).Magnitude()>1e-10||
           std::abs(gp_Vec(a.origin,b.origin).Dot(u))>tol)reject(touch);
        const auto overlap=common(a.face,b.face);
        GProp_GProps properties;
        BRepGProp::SurfaceProperties(overlap,properties);
        if(!(properties.Mass()>tol*tol))reject(touch);
        // Follow the first Part's axes through rigid placement changes.
        // Prefer projected X, using Y for a face perpendicular to X.
        auto x=gp_Vec(1,0,0).Transformed(a.transform);
        if(std::abs(x.Dot(u))>1.-1e-9)x=gp_Vec(0,1,0).Transformed(a.transform);
        x=(x-u*x.Dot(u)).Normalized();
        const auto y=u.Crossed(x).Normalized();
        return {vec(properties.CentreOfMass().XYZ()),vec(x.XYZ()),vec(y.XYZ()),vec(u.XYZ()),
                std::sqrt(properties.Mass())};
    }
    if(d.kind==WeldDefinition::Kind::Fillet) {
        auto t=u.Crossed(v);
        if(t.Magnitude()<tol)reject(bad_route);
        t.Normalize();
        BRepAlgoAPI_Section section(a.face,b.face);
        if(!section.IsDone())reject(bad_route);
        auto edges=lines(section.Shape());
        if(edges.empty())reject(bad_route);
        const auto origin=edges[0].a;
        std::vector<std::pair<double,double>> ranges;
        for(const auto& edge:edges) {
            double from=gp_Vec(origin,edge.a).Dot(t),to=gp_Vec(origin,edge.b).Dot(t);
            if(from>to)std::swap(from,to);
            ranges.emplace_back(from,to);
        }
        std::sort(ranges.begin(),ranges.end());
        auto [start,end]=ranges.front();
        for(const auto& [p,q]:ranges){if(p>end+tol)reject(bad_route);end=std::max(end,q);}
        if(end-start<=tol)reject(bad_route);
        // Directions on the selected faces, away from both material interiors.
        const auto first=t.Crossed(u).Normalized(),second=v.Crossed(t).Normalized();
        return {vec(origin.Translated(t*start).XYZ()),vec(t.XYZ()),vec(first.XYZ()),vec(second.XYZ()),end-start};
    }
    // A square butt uses the exact rectangular overlap of the facing lands.
    // The longer side is the seam and the shorter one is the available depth.
    const double gap=gp_Vec(a.origin,b.origin).Dot(u);
    if(gap<=tol||u.Dot(v)>0||u.Crossed(v).Magnitude()>1e-9)
        reject("Select opposite parallel faces with a positive root gap.");
    gp_Trsf move;move.SetTranslation(u*(-gap));
    auto overlap=common(a.face,b.face.Moved(TopLoc_Location(move)));
    const auto edges=lines(overlap);
    if(edges.size()!=4)reject(bad_route);
    const auto longest=std::ranges::max_element(edges,{},[](const Line& l){return l.a.Distance(l.b);});
    auto t=gp_Vec(longest->a,longest->b).Normalized();
    // Boolean edge order and orientation can change on regeneration. Orient
    // the seam against the first support's local axes, not a global axis.
    const auto plane=BRepAdaptor_Surface(a.face).Plane();
    const double x=t.Dot(gp_Vec(plane.XAxis().Direction()));
    const double y=t.Dot(gp_Vec(plane.YAxis().Direction()));
    if((std::abs(x)+1e-10>=std::abs(y)?x:y)<0)t.Reverse();
    auto depth=u.Crossed(t);
    double lo=0,hi=0,low=0,high=0;
    for(const auto& e:edges)for(const auto& p:{e.a,e.b}) {
        const auto delta=gp_Vec(longest->a,p);
        lo=std::min(lo,delta.Dot(t));hi=std::max(hi,delta.Dot(t));
        low=std::min(low,delta.Dot(depth));high=std::max(high,delta.Dot(depth));
    }
    if(high-low<=tol||std::abs((hi-lo)-(high-low))<=tol||std::abs(area(overlap)-(hi-lo)*(high-low))>tol*(hi-lo+high-low))reject(bad_route);
    const auto start=longest->a.Translated(t*lo+depth*low);
    return {vec(start.XYZ()),vec(t.XYZ()),vec(u.XYZ()),vec(depth.XYZ()),hi-lo,gap,high-low};
}

struct Section {
    std::vector<gp_Pnt> profile;
    gp_Pnt crown;
    std::array<std::optional<gp_Pnt>,2> sides;
    gp_Vec along;
};
std::vector<Section> sections(const WeldDefinition& d,const WeldRoute& r) {
    const double length=d.full?r.span:d.length,offset=d.start_offset(r.span);
    const auto count=d.full?1u:d.count;
    if(count>1&&d.pitch<=length+tol)
        reject("Enter a positive length. For separate welds the pitch must exceed the length.");
    if(!d.full&&count>0&&(offset<-tol||offset+d.run_length()>r.span+tol))
        reject("The weld run and offset exceed the available length.");
    if(count==0||count>1000||length<=tol||offset<-tol||d.size<=tol)
        reject("Check weld size, offset, length, pitch and count.");
    auto root=point(r.start);
    auto t=axis(r.tangent),u=axis(r.first),v=axis(r.second);
    if(d.reverse){root.Translate(t*r.span);t.Reverse();}
    const bool fillet=d.kind==WeldDefinition::Kind::Fillet;
    if(d.is_flare()&&d.opposite) {
        if(r.depth>tol)reject(bad_fit);
        v.Reverse();
    }
    if(d.kind==WeldDefinition::Kind::Butt&&d.opposite){root.Translate(v*r.depth);v.Reverse();}
    // With an inward arc the throat is measured to its midpoint.
    // Reinforcement does not increase the specified throat.
    const double chord_height=d.size-std::min(0.,d.crown);
    const double leg=fillet?2*chord_height/(u+v).Magnitude():0.;
    const double width=fillet?leg*(u-v).Magnitude():r.gap;
    if(!d.is_flare()&&(std::abs(d.crown)>width/2||width<=tol))reject(bad_fit);
    if(d.kind==WeldDefinition::Kind::Butt&&(d.size>r.depth+tol||d.size+d.crown<=tol))reject(bad_fit);
    if(fillet&&d.crown<0) {
        // The circular arc must stay inside the two legs up to each toe.
        const double half=width/2,h=-d.crown;
        if(2*h*half*half>chord_height*(half*half-h*h))reject(bad_fit);
    }
    std::vector<Section> result;
    for(unsigned i=0;i<count;++i) {
        const auto p=root.Translated(t*(offset+i*d.pitch));
        Section s;s.along=t*length;
        if(d.is_flare()) {
            const auto side=[&](unsigned index) {
                const double radius=r.radii[index];
                const auto foot=index?p.Translated(u*r.gap):p;
                if(!radius)return foot.Translated(v*d.size);
                const double y=r.depth+d.size;
                if(y>radius+tol)reject(bad_fit);
                const auto height=[&](double z){return std::sqrt(std::max(0.,radius*radius-z*z));};
                const auto outward=index?u:-u;
                const auto centre=foot.Translated(outward*height(r.depth)-v*r.depth);
                const auto toe=centre.Translated(v*std::min(radius,y)-outward*height(y));
                const auto bisector=(gp_Vec(centre,foot)+gp_Vec(centre,toe)).Normalized();
                s.sides[index]=centre.Translated(bisector*radius);
                return toe;
            };
            const auto first=side(0),last=side(1);
            s.profile={first,p};
            if(r.gap>tol)s.profile.push_back(p.Translated(u*r.gap));
            s.profile.push_back(last);
            const auto chord=gp_Vec(first,last);
            if(chord.Magnitude()<=tol||std::abs(d.crown)>chord.Magnitude()/2||d.size+d.crown<=tol)reject(bad_fit);
            s.crown=first.Translated(chord*.5+v*d.crown);
        } else if(fillet) {
            s.profile={p.Translated(u*leg),p,p.Translated(v*leg)};
            s.crown=p.Translated((u+v).Normalized()*(chord_height+d.crown));
        } else {
            const auto across=u*r.gap;
            s.profile={p,p.Translated(v*d.size),p.Translated(across+v*d.size),p.Translated(across)};
            s.crown=p.Translated(across*.5-v*d.crown);
        }
        result.push_back(std::move(s));
    }
    return result;
}
TopoDS_Shape prism(const Section& s,const Support& a,const Support& b,bool crowned) {
    const auto& p=s.profile;
    BRepBuilderAPI_MakeWire wire;
    for(std::size_t i=1;i<p.size();++i) {
        const auto middle=i==1?s.sides[0]:i==p.size()-1?s.sides[1]:std::nullopt;
        const auto edge=middle?BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(p[i-1],*middle,p[i]).Value()).Edge():
            BRepBuilderAPI_MakeEdge(p[i-1],p[i]).Edge();
        wire.Add(edge);
        if(i==1||i==p.size()-1) {
            const auto strip=BRepPrimAPI_MakePrism(edge,s.along).Shape();
            const double contact=area(strip);
            if(std::abs(area(common(strip,i==1?a.face:b.face))-contact)>1e-7*std::max(1.,contact))
                reject(bad_fit);
        }
    }
    if(crowned)wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(p.back(),s.crown,p.front()).Value()).Edge());
    else wire.Add(BRepBuilderAPI_MakeEdge(p.back(),p.front()).Edge());
    const auto face=BRepBuilderAPI_MakeFace(wire.Wire(),true).Face();
    auto solid=BRepPrimAPI_MakePrism(face,s.along).Shape();
    if(!BRepCheck_Analyzer(solid).IsValid()||solid.ShapeType()!=TopAbs_SOLID||volume(solid)<=1e-12)
        reject(invalid);
    return solid;
}
void check_interference(const TopoDS_Shape& deposit,const TopoDS_Shape& other) {
    if(other.IsNull())return;
    Bnd_Box left,right;BRepBndLib::Add(deposit,left,false);BRepBndLib::Add(other,right,false);
    if(!left.IsOut(right)&&volume(common(deposit,other))>1e-8)
        reject("Weld metal overlaps an existing solid or another weld.");
}
}

WeldEdgeInput weld_edge_input(const assembly::PartOccurrence& part,const kernel::ViewerEdge& pick) try {
    if(!pick.reference.valid()||part.source_missing||!part.placement_valid)reject(bad_route);
    // Display data supplies only the stable IDs. Use the actual B-Rep for
    // straightness, endpoints and incidence, even on a split or trimmed edge.
    std::vector<kernel::CalculatedTopologyReference> ids{kernel::EdgeReference{pick.reference.owner_id,pick.reference.semantic_key,{}}};
    const auto add=[&](const kernel::FaceReference& face){
        if(!face.valid())return;
        kernel::FaceReference local{face.owner_id,face.semantic_key,{}};
        if(std::none_of(ids.begin()+1,ids.end(),[&](const auto& id){return std::get<kernel::FaceReference>(id)==local;}))
            ids.emplace_back(std::move(local));
    };
    for(const auto& face:pick.edge_treatment_side_references)add(face);
    if(ids.size()<3)for(const auto& face:part.calculated_source->mesh.triangle_references)add(face);
    const auto native=kernel::read_calculated_body_topology(part.calculated_source.get(),ids);
    const auto& shapes=native.referenced_shapes;
    if(shapes.size()!=ids.size()||shapes.front().size()!=1)reject(bad_route);
    const auto& edge=shapes.front().front();
    BRepAdaptor_Curve curve(TopoDS::Edge(edge));
    if(curve.GetType()!=GeomAbs_Line)reject(bad_route);
    const auto transform=placement(part.placement);
    WeldEdgeInput result;
    result.start=vec(curve.Value(curve.FirstParameter()).Transformed(transform).XYZ());
    result.end=vec(curve.Value(curve.LastParameter()).Transformed(transform).XYZ());
    for(std::size_t i=1;i<shapes.size();++i) {
        if(shapes[i].size()!=1)continue;
        const auto& face=shapes[i].front();
        if(BRepAdaptor_Surface(TopoDS::Face(face)).GetType()!=GeomAbs_Plane)continue;
        for(TopExp_Explorer it(face,TopAbs_EDGE);it.More();it.Next())if(edge.IsSame(it.Current())) {
            const auto& ref=std::get<kernel::FaceReference>(ids[i]);
            result.faces.push_back({part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key});
            break;
        }
    }
    if(result.faces.empty())reject(bad_route);
    return result;
} catch(const Standard_Failure&){reject(bad_route);}

bool weld_edge_matches(const WeldEdgeInput& edge,const assembly::WeldRoute& guide,
                       const assembly::WeldDefinition& d,unsigned row) {
    auto root=point(guide.start);
    const auto t=axis(guide.tangent);
    if(d.kind==assembly::WeldDefinition::Kind::Butt&&row==1)root.Translate(axis(guide.first)*guide.gap);
    const gp_Vec a(root,point(edge.start)),b(root,point(edge.end));
    const auto parallel=gp_Vec(point(edge.start),point(edge.end));
    if(parallel.Magnitude()<=tol||parallel.Crossed(t).Magnitude()>tol)return false;
    const auto from=a.Dot(t),to=b.Dot(t);
    if(std::min(from,to)>tol||std::max(from,to)<guide.span-tol)return false;
    const auto distance=a-t*from;
    return distance.Magnitude()<=tol||(d.kind==assembly::WeldDefinition::Kind::Butt&&(distance-axis(guide.second)*guide.depth).Magnitude()<=tol);
}

assembly::WeldRoute weld_guide(const assembly::AssemblyDocument& doc,const assembly::WeldDefinition& d) try {
    return route(resolve(doc,d.faces[0]),resolve(doc,d.faces[1]),d);
} catch(const Standard_Failure&){reject(bad_route);}

void calculate_weld(const assembly::AssemblyDocument& doc,assembly::Weld& w) try {
    const auto& d=w.definition;
    if(!d.is_spot()&&(d.material.empty()||!std::isfinite(d.density_kg_m3)||d.density_kg_m3<=0))
        reject("Choose a weld material with a positive density.");
    if(!std::isfinite(d.size)||!std::isfinite(d.offset)||!std::isfinite(d.length)||
        !std::isfinite(d.pitch)||!std::isfinite(d.crown))reject(invalid);
    const auto suppressed=doc.effectively_suppressed_occurrences();
    if(d.faces[0].occurrence==d.faces[1].occurrence||suppressed.contains(d.faces[0].occurrence)||
        suppressed.contains(d.faces[1].occurrence))reject(missing);
    const auto a=resolve(doc,d.faces[0]),b=resolve(doc,d.faces[1]);
    const auto frame=route(a,b,d);
    if(d.is_spot()) {
        auto discs=spot_discs(d,frame);
        for(const auto& disc:discs) {
            const gp_Circ circle(gp_Ax2(point(disc.centre),gp_Dir(axis(disc.normal))),disc.radius);
            const auto edge=BRepBuilderAPI_MakeEdge(circle).Edge();
            const auto wire=BRepBuilderAPI_MakeWire(edge).Wire();
            const auto patch=BRepBuilderAPI_MakeFace(wire,true).Face();
            const double expected=std::numbers::pi*disc.radius*disc.radius;
            for(const auto* sheet:{&a,&b}) {
                const double covered=area(common(patch,sheet->face));
                if(!(covered>0)||std::abs(covered-expected)>1e-7*expected)
                    reject("Each spot must lie entirely on both sheets, clear of holes and edges.");
            }
            for(const auto& other:doc.welds)if(!other.suppressed&&other.id!=w.id&&other.spots) {
                const auto& f=other.definition.faces;
                if(!((f[0]==d.faces[0]&&f[1]==d.faces[1])||(f[0]==d.faces[1]&&f[1]==d.faces[0])))continue;
                for(const auto& old:*other.spots)
                    if(point(disc.centre).Distance(point(old.centre))<=disc.radius+old.radius+tol)
                        reject("Spot welds must not overlap.");
            }
        }
        w.route=frame;w.solid.reset();
        w.spots=std::make_shared<const std::vector<WeldSpot>>(std::move(discs));
        return;
    }
    TopoDS_Compound deposit;BRep_Builder builder;builder.MakeCompound(deposit);
    for(const auto& section:sections(d,frame))builder.Add(deposit,prism(section,a,b,d.crown!=0));
    check_interference(deposit,a.body);check_interference(deposit,b.body);
    for(const auto& other:doc.welds)if(!other.suppressed&&other.id!=w.id&&other.solid)
        check_interference(deposit,kernel::read_calculated_body_shape(other.solid->get()));
    for(const auto& part:doc.components) {
        if(is_skeleton(part)||suppressed.contains(part.occurrence_id)||
            part.occurrence_id==d.faces[0].occurrence||part.occurrence_id==d.faces[1].occurrence)continue;
        if(part.source_missing||!part.placement_valid)reject(missing);
        if(part.calculated_source->kernel_shape.empty()&&part.source_kind==ComponentSourceKind::Assembly) {
            const auto native=assembly::calculate_component_body(part,kernel::OcctKernel{});
            if(!native.kernel_shape.empty())check_interference(deposit,kernel::read_calculated_body_shape(native).Moved(TopLoc_Location(placement(part.placement))));
        } else if(!part.calculated_source->kernel_shape.empty()) {
            check_interference(deposit,kernel::read_calculated_body_shape(part.calculated_source.get()).Moved(TopLoc_Location(placement(part.placement))));
        }
    }
    auto solid=kernel::make_weld_result(deposit,w.id);
    if(!solid.has_solid()||solid.kernel_shape.empty()||!std::isfinite(solid.volume))reject(invalid);
    if(d.centred&&!d.full)w.definition.offset=d.start_offset(frame.span);
    w.spots.reset();w.route=frame;w.solid=kernel::BodySnapshot(std::move(solid));
} catch(const Standard_Failure&){reject(invalid);}

void regenerate_welds(assembly::AssemblyDocument& doc) {
    if(doc.welds.empty())return;
    for(auto& weld:doc.welds)weld.invalidate();
    for(auto& weld:doc.welds)if(!weld.suppressed) {
        try{calculate_weld(doc,weld);}
        catch(const std::invalid_argument&){weld.invalidate();}
        catch(const std::runtime_error&){weld.invalidate();}
    }
}

std::vector<assembly::WeldContacts> weld_contacts(const assembly::Weld& weld) {
    std::vector<assembly::WeldContacts> result;
    // The FEM strip contract is planar. A chord cannot represent a curved bond.
    if(weld.suppressed||!weld.solid||!weld.route||weld.definition.is_flare())return result;
    // Exactly the two ruled strips checked against the supporting faces by
    // prism(). The cap, root and reinforcement never become bonded patches.
    for(const auto& section:sections(weld.definition,*weld.route)) {
        const auto& p=section.profile;
        const auto strip=[&](std::size_t edge) {
            return assembly::WeldStrip{vec(p[edge].XYZ()),vec(section.along.XYZ()),
                                      vec(gp_Vec(p[edge],p[edge+1]).XYZ())};
        };
        result.push_back({strip(0),strip(p.size()-2)});
    }
    return result;
}

std::vector<kernel::ViewerEdge> weld_preview(const assembly::Weld& w) {
    std::vector<kernel::ViewerEdge> edges;
    if(!w.route||w.suppressed)return edges;
    const auto add=[&](gp_Pnt a,gp_Pnt b) {
        kernel::ViewerEdge edge;edge.points={vec(a.XYZ()),vec(b.XYZ())};
        edge.display_owner_id=w.id;edges.push_back(std::move(edge));
    };
    try {
        if(w.definition.is_spot())return spot_wires(spot_discs(w.definition,*w.route),w.id);
        for(const auto& s:sections(w.definition,*w.route)) {
            const auto& p=s.profile;
            for(const auto& q:p)add(q,q.Translated(s.along));
            for(const auto offset:{gp_Vec(0,0,0),s.along}) {
                const auto draw=[&](gp_Pnt a,gp_Pnt b,const std::optional<gp_Pnt>& mid) {
                    if(!mid){add(a.Translated(offset),b.Translated(offset));return;}
                    const auto arc=GC_MakeArcOfCircle(a,*mid,b).Value();
                    auto prev=a.Translated(offset);
                    for(int i=1;i<=24;++i) {
                        auto next=arc->Value(arc->FirstParameter()+(arc->LastParameter()-arc->FirstParameter())*i/24.).Translated(offset);
                        add(prev,next);prev=next;
                    }
                };
                for(std::size_t i=1;i<p.size();++i)
                    draw(p[i-1],p[i],i==1?s.sides[0]:i==p.size()-1?s.sides[1]:std::nullopt);
                draw(p.back(),p.front(),w.definition.crown==0?std::nullopt:std::optional{s.crown});
            }
        }
    } catch(const Standard_Failure&){edges.clear();}
    catch(const std::exception&){edges.clear();}
    return edges;
}
}
