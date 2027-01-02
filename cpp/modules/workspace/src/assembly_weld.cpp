#include <zima/workspace/assembly_weld.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/assembly/weld_support.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <zima/kernel/calculated_topology.hpp>
#include <BRepTools.hxx>
#include <zima/document/helical_geometry.hpp>
#include <BRep_Tool.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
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
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <NCollection_IndexedMap.hxx>
#include <limits>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pln.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Circ.hxx>
#include <sstream>
#include <set>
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
constexpr auto bad_limit="Select a crossing plane, a nonparallel straight edge or a vertex. The start must precede the end on a straight weld.";
Vec3 vec(gp_XYZ p){return {p.X(),p.Y(),p.Z()};}
gp_Pnt point(Vec3 v){return {v.x,v.y,v.z};}
gp_Vec axis(Vec3 v){return {v.x,v.y,v.z};}
gp_Trsf placement(const ComponentPlacement& p) {
    const auto r=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
    gp_Trsf result;
    result.SetValues(r[0],r[1],r[2],p.x,r[3],r[4],r[5],p.y,r[6],r[7],r[8],p.z);
    return result;
}
struct WeldPart {
    const PartOccurrence* source;
    gp_Trsf transform;
};
WeldPart weld_part(const AssemblyDocument& doc,const WeldFace& ref) {
    const auto* part=doc.find_occurrence(ref.occurrence);
    if(!part||part->source_missing||!part->placement_valid||is_skeleton(*part)||
       !weld_support_current(*part,ref)||!part->calculated_source->calculation_errors.empty())reject(missing);
    if(ref.pattern_path.empty())return {part,placement(part->placement)};

    // Mirror pattern_body's order on the exact native shapes. The aggregate
    // mesh has neither unique face keys nor authoritative surface geometry.
    const auto path=InstancePath::decode(ref.pattern_path);
    const auto* seed=weld_source(doc,*part,ref.pattern_path);
    if(!seed||!seed->calculated_source->calculation_errors.empty())reject(missing);
    const auto pattern=kernel::validated_pattern(*part->derived_copy->pattern);
    for(unsigned i=1;i<pattern.count;++i) {
        if(kernel::pattern_copy_id(pattern,i)!=path.occurrence_ids.front())continue;
        if(!kernel::pattern_copy_enabled(pattern,i))break;
        const auto origin=kernel::pattern_point({},pattern,i);
        const auto x=kernel::pattern_vector({1,0,0},pattern,i);
        const auto y=kernel::pattern_vector({0,1,0},pattern,i);
        const auto z=kernel::pattern_vector({0,0,1},pattern,i);
        gp_Trsf move;
        move.SetValues(x.x,y.x,z.x,origin.x,x.y,y.y,z.y,origin.y,x.z,y.z,z.z,origin.z);
        return {seed,placement(part->placement)*move*placement(seed->placement)};
    }
    reject(missing);
}
struct Support {
    TopoDS_Shape body;
    TopoDS_Face face;
    gp_Vec normal;
    gp_Pnt origin;
    gp_Trsf transform;
    double radius{};
    gp_Vec direction;
    bool inside{};
    std::vector<TopoDS_Face> chain;
};
Support resolve(const AssemblyDocument& doc,const WeldFace& ref,bool allow_chain=false) {
    const auto [part,transform]=weld_part(doc,ref);
    kernel::CalculatedBodyTopology native;
    try {
        native=kernel::read_calculated_body_topology(part->calculated_source.get(),
            {kernel::FaceReference{ref.owner,ref.key,{}}});
    } catch(const std::exception&){reject(missing);}
    if(native.referenced_shapes.size()!=1||native.referenced_shapes[0].empty())reject(missing);
    const auto loc=TopLoc_Location(transform);
    if(native.referenced_shapes[0].size()>1) {
        if(!allow_chain)reject(missing);
        Support result;result.body=native.shape.Moved(loc);
        for(TopExp_Explorer it(native.shape,TopAbs_FACE);it.More();it.Next()) {
            if(std::ranges::any_of(native.referenced_shapes[0],[&](const auto& f){return it.Current().IsSame(f);}))
                result.chain.push_back(TopoDS::Face(it.Current().Moved(loc)));
        }
        if(result.chain.size()!=native.referenced_shapes[0].size())reject(missing);
        return result;
    }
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
        const bool inside=du.Crossed(dv).Dot(radial)*sign<=0;
        return {native.shape.Moved(loc),face,{},cylinder.Location(),transform,
                cylinder.Radius(),gp_Vec(cylinder.Axis().Direction()),inside};
    }
    if(surface.GetType()!=GeomAbs_Plane)reject(missing);
    gp_Pnt origin;gp_Vec du,dv;
    surface.D1(0.,0.,origin,du,dv);
    gp_Vec normal=du.Crossed(dv).Normalized();
    if(face.Orientation()==TopAbs_REVERSED)normal.Reverse();
    return {native.shape.Moved(loc),face,normal,origin,transform};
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
std::vector<Line> lines(const TopoDS_Shape& s,bool straight_only=false) {
    std::vector<Line> out;
    for(TopExp_Explorer it(s,TopAbs_EDGE);it.More();it.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
        if(c.GetType()!=GeomAbs_Line){if(straight_only)continue;reject(bad_route);}
        out.push_back({c.Value(c.FirstParameter()),c.Value(c.LastParameter())});
    }
    return out;
}
// The root is a pair of finite generators, not the intersection of two
// untrimmed surfaces. Project along the plane normal (or the line of
// centres) and use only the common, uninterrupted axial interval.
WeldRoute flare_route(const Support& a,const Support& b,const WeldDefinition& d) {
    if(a.inside||b.inside||!b.radius||(a.radius>0)!=(d.kind==WeldDefinition::Kind::FlareV))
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
    WeldRoute frame{vec(root.Translated(t*start).XYZ()),vec(t.XYZ()),vec(u.XYZ()),vec(v.XYZ()),
            end-start,gap,y,{a.radius,b.radius}};
    frame.limit=(top<=tol?(d.opposite?top:-bottom):(d.opposite?-bottom:top))-y;
    frame.limit=std::max(0.,frame.limit);
    return frame;
}
// A rib aligned with the cylinder axis has a straight, finite root edge.
// Its end can be tangent at mid-width, leaving a small gap at either flank.
WeldRoute rib_route(const Support& plane,const Support& cylinder) {
    if(plane.radius||cylinder.inside)reject(bad_route);
    const auto u=plane.normal;
    const auto z=cylinder.direction;
    const auto radius=cylinder.radius;
    const auto offset=gp_Vec(cylinder.origin,plane.origin).Dot(u);
    if(offset<-tol||offset>=radius-tol)reject(bad_fit);
    const double x=std::max(0.,offset),y=std::sqrt(radius*radius-x*x);
    auto v=z.Crossed(u).Normalized();
    std::optional<WeldRoute> chosen;
    for(const auto& edge:lines(plane.face,true)) {
        const auto along=gp_Vec(edge.a,edge.b);
        if(along.Magnitude()<=tol||along.Crossed(z).Magnitude()>tol)continue;
        const double h=gp_Vec(cylinder.origin,edge.a).Dot(v);
        const double gap=std::abs(h)-y;
        if(gap<-tol||(chosen&&gap>chosen->gap+tol))continue;
        const auto up=h<0?-v:v;
        const auto t=u.Crossed(up);
        const auto start=along.Dot(t)>0?edge.a:edge.b;
        const auto foot=start.Translated(-up*gap);
        const auto generator=BRepBuilderAPI_MakeEdge(foot,foot.Translated(t*along.Magnitude())).Edge();
        const auto spans=lines(common(generator,cylinder.face));
        if(spans.empty())continue;
        if(spans.size()!=1||(chosen&&std::abs(chosen->gap-gap)<=tol))reject(bad_route);
        const auto& segment=spans.front();
        const auto delta=gp_Vec(segment.a,segment.b);
        const auto root=(delta.Dot(t)>0?segment.a:segment.b).Translated(up*gap);
        chosen=WeldRoute{vec(root.XYZ()),vec(t.XYZ()),vec(u.XYZ()),vec(up.XYZ()),
                         delta.Magnitude(),std::max(0.,gap),x,{0.,radius}};
    }
    if(!chosen)reject(bad_route);
    return *chosen;
}
WeldRoute circular_route(const Support& a,const Support& b) {
    const auto& plane=a.radius?b:a;
    const auto& cylinder=a.radius?a:b;
    if(plane.radius||plane.normal.Crossed(cylinder.direction).Magnitude()>1e-10)reject(bad_route);
    BRepAlgoAPI_Section section(a.face,b.face);
    if(!section.IsDone())reject(bad_route);
    TopExp_Explorer it(section.Shape(),TopAbs_EDGE);
    if(!it.More())reject(bad_route);
    BRepAdaptor_Curve curve(TopoDS::Edge(it.Current()));
    it.Next();if(it.More()||curve.GetType()!=GeomAbs_Circle)reject(bad_route);
    const auto circle=curve.Circle();
    auto z=a.radius?-plane.normal:plane.normal;
    if(cylinder.inside)z.Reverse();
    auto start=curve.Value(circle.Axis().Direction().Dot(gp_Dir(z))>0?curve.FirstParameter():curve.LastParameter());
    // A full circle has no physical end. Use its authored cylindrical
    // frame, independent of Boolean section edge ordering and placement.
    if(std::abs(curve.LastParameter()-curve.FirstParameter()-2*std::numbers::pi)<1e-10)
        start=circle.Location().Translated(gp_Vec(BRepAdaptor_Surface(cylinder.face).Cylinder().XAxis().Direction())*circle.Radius());
    const auto radial=gp_Vec(circle.Location(),start).Normalized();
    const auto normal=cylinder.inside?-radial:radial;
    const double angle=curve.LastParameter()-curve.FirstParameter();
    WeldRoute r{vec(start.XYZ()),vec(z.Crossed(radial).XYZ()),
        vec((a.radius?plane.normal:normal).XYZ()),vec((a.radius?normal:plane.normal).XYZ()),angle*circle.Radius()};
    r.axis=vec(z.XYZ());r.centre=vec(circle.Location().XYZ());r.angle=angle;
    return r;
}
constexpr auto bad_ends="Select opposing parallel end faces with overlapping material.";
constexpr auto bad_blend="Select two separated ends with corresponding outer and inner contours.";
TopoDS_Shape butt_region(const Support& a,const Support& b,double gap) {
    gp_Trsf move;move.SetTranslation(a.normal*(-gap));
    return common(a.face,b.face.Moved(TopLoc_Location(move)));
}
std::vector<TopoDS_Wire> end_wires(const TopoDS_Face& face) {
    std::vector<TopoDS_Wire> out{BRepTools::OuterWire(face)};
    for(TopExp_Explorer it(face,TopAbs_WIRE);it.More();it.Next())
        if(!it.Current().IsSame(out.front()))out.push_back(TopoDS::Wire(it.Current()));
    if(out.size()>2)reject(bad_blend);
    return out;
}
TopoDS_Shape blend_ends(const Support& a,const Support& b) {
    const auto left=end_wires(a.face),right=end_wires(b.face);
    if(left.size()!=right.size())reject(bad_blend);
    TopoDS_Shape solid;
    for(unsigned i=0;i<left.size();++i) {
        BRepOffsetAPI_ThruSections loft(true,true,tol);
        loft.CheckCompatibility(true);
        loft.AddWire(left[i]);loft.AddWire(right[i]);loft.Build();
        if(!loft.IsDone())reject(bad_blend);
        if(!i)solid=loft.Shape();
        else {
            BRepAlgoAPI_Cut cut(solid,loft.Shape());
            if(!cut.IsDone()||cut.HasErrors())reject(bad_blend);
            solid=cut.Shape();
        }
    }
    for(const auto& f:{a.face,b.face}) {
        const auto expected=area(f);
        if(std::abs(area(common(solid,f))-expected)>tol*expected)reject(bad_blend);
    }
    return solid;
}
WeldRoute end_route(const Support& a,const Support& b,const WeldDefinition& d) {
    const auto u=a.normal;
    const auto distance=gp_Vec(a.origin,b.origin).Dot(u);
    if(distance<-tol||u.Dot(b.normal)>0||u.Crossed(b.normal).Magnitude()>1e-9)reject(bad_ends);
    const auto gap=distance>tol?distance:0.;
    if(d.blend&&gap==0)reject(bad_blend);
    const auto region=d.blend?TopoDS_Shape(a.face):butt_region(a,b,gap);
    if(area(region)<=tol*tol)reject(bad_ends);
    const auto t=gp_Vec(BRepAdaptor_Surface(a.face).Plane().XAxis().Direction());
    WeldRoute frame{vec(a.origin.XYZ()),vec(t.XYZ()),vec(u.XYZ()),vec(u.Crossed(t).XYZ()),0.,gap};
    auto outline=[&](const TopoDS_Shape& patch,bool project) {
        for(TopExp_Explorer it(patch,TopAbs_EDGE);it.More();it.Next()) {
            const auto e=TopoDS::Edge(it.Current());
            if(BRep_Tool::Degenerated(e))continue;
            BRepAdaptor_Curve c(e);
            auto& line=frame.outline.emplace_back();
            const int n=c.GetType()==GeomAbs_Line?1:32;
            for(int i=0;i<=n;++i)
                line.push_back(vec(c.Value(c.FirstParameter()+(c.LastParameter()-c.FirstParameter())*i/n).XYZ()));
            if(!frame.span)frame.start=line.front();
            frame.span+=GCPnts_AbscissaPoint::Length(c);
            if(project&&gap>0) {
                auto copy=line;
                for(auto& p:copy)p=vec(point(p).Translated(u*gap).XYZ());
                frame.outline.push_back(std::move(copy));
            }
        }
    };
    outline(region,!d.blend);
    if(d.blend)outline(b.face,false);
    if(frame.outline.empty())reject(bad_ends);
    return frame;
}
// Select the trimmed flanks themselves. The straight face fixes the depth
// direction for a half V. On a V, the line joining the two toes fixes it.
WeldRoute groove_route(const Support& a,const Support& b,const WeldDefinition& d) {
    auto t=a.normal.Crossed(b.normal);
    if(a.radius||b.radius||t.Magnitude()<1e-10)reject(bad_fit);
    t.Normalize();
    const auto local=t.Transformed(a.transform.Inverted());
    int major=1;
    for(int k=2;k<=3;++k)if(std::abs(local.Coord(k))>std::abs(local.Coord(major))+1e-10)major=k;
    if(local.Coord(major)<0)t.Reverse();

    const bool half=d.kind==WeldDefinition::Kind::SingleBevel;
    auto u=half?a.normal:(a.normal-b.normal).Normalized();
    auto v=(b.normal-u*b.normal.Dot(u)).Normalized();
    // Circular cutouts and distant corner rounds need not belong to the
    // straight run. prism() verifies both contact strips against the full trims.
    const auto first=lines(a.face,true),second=lines(b.face,true);
    if(first.empty()||second.empty())reject(bad_fit);
    if(!half) {
        const auto toe=[&](const auto& edges) {
            auto result=edges.front().a;
            for(const auto& edge:edges)for(const auto& p:{edge.a,edge.b})
                if(gp_Vec(result,p).Dot(v)>tol)result=p;
            return result;
        };
        auto across=gp_Vec(toe(first),toe(second));
        across-=t*across.Dot(t);
        if(across.Dot(u)<=tol)reject(bad_fit);
        u=across.Normalized();
        v=(v-u*v.Dot(u)).Normalized();
    }
    if(a.normal.Dot(u)<=1e-10||b.normal.Dot(u)>=-1e-10||
       (!half&&a.normal.Dot(v)<=1e-10)||b.normal.Dot(v)<=1e-10)reject(bad_fit);

    // Restrict both depth and length to the common interval. A root land
    // below the selected slopes is outside the deposit.
    const auto interval=[&](const gp_Vec& direction) {
        const auto range=[&](const auto& edges) {
            double lo=gp_Vec(a.origin,edges.front().a).Dot(direction),hi=lo;
            for(const auto& edge:edges)for(const auto& p:{edge.a,edge.b}) {
                const double x=gp_Vec(a.origin,p).Dot(direction);
                lo=std::min(lo,x);hi=std::max(hi,x);
            }
            return std::pair{lo,hi};
        };
        const auto x=range(first),y=range(second);
        const double lo=std::max(x.first,y.first),hi=std::min(x.second,y.second);
        if(hi-lo<=tol)reject(bad_fit);
        return std::pair{lo,hi};
    };
    const auto [start,end]=interval(t);
    const auto [low,high]=interval(v);
    const auto base=a.origin.Translated(t*start+v*low);
    const auto position=[&](const Support& s) {
        return gp_Vec(base,s.origin).Dot(s.normal)/u.Dot(s.normal);
    };
    const auto left=position(a),gap=position(b)-left;
    if(gap<-tol)reject(bad_fit);
    WeldRoute r{vec(base.Translated(u*left).XYZ()),vec(t.XYZ()),vec(u.XYZ()),vec(v.XYZ()),
                end-start,gap>tol?gap:0.,0.};
    r.limit=high-low;
    r.slopes={half?0.:a.normal.Dot(v)/a.normal.Dot(u),-b.normal.Dot(v)/b.normal.Dot(u)};
    return r;
}
WeldRoute route(const Support& a,const Support& b,const WeldDefinition& d) {
    if(d.is_groove())return groove_route(a,b,d);
    if(d.is_flare())return flare_route(a,b,d);
    if(d.kind==WeldDefinition::Kind::Fillet&&(a.radius||b.radius)) {
        const auto& plane=a.radius?b:a;
        const auto& cylinder=a.radius?a:b;
        if(!plane.radius&&std::abs(plane.normal.Dot(cylinder.direction))<=1e-10)
            return rib_route(plane,cylinder);
        return circular_route(a,b);
    }
    if(a.radius||b.radius)reject(missing);
    auto u=a.normal,v=b.normal;
    if(d.resistance()) {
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
    if(d.to_rim)return end_route(a,b,d);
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

gp_Ax1 revolution(const WeldRoute& r) {
    return {point(r.centre),gp_Dir(axis(r.axis))};
}
gp_Pnt travel(const WeldRoute& r,gp_Pnt p,double fraction=1.) {
    if(r.angle>0)return p.Rotated(revolution(r),r.angle*fraction);
    return p.Translated(axis(r.tangent)*(r.span*fraction));
}
gp_Pnt endpoint(const WeldRoute& r){return travel(r,point(r.start));}
constexpr auto disconnected="Select consecutive weld faces without gaps or branches.";
constexpr auto corner_error="This corner cannot be joined on the selected faces.";
bool touches(gp_Pnt a,gp_Pnt b){return a.Distance(b)<=tol;}
using Pair=std::array<WeldFace,2>;
struct WeldInputs {
    std::vector<std::pair<WeldFace,Support>> supports;
    const AssemblyDocument& doc;
    bool allow_chain{};
    TopoDS_Shape bevel_fill;
    const Support& get(const WeldFace& ref) {
        for(const auto& item:supports)if(item.first==ref)return item.second;
        return supports.emplace_back(ref,resolve(doc,ref,allow_chain)).second;
    }
    WeldInputs(const AssemblyDocument& model,const WeldDefinition& d):doc(model) {
        allow_chain=d.kind==WeldDefinition::Kind::SingleBevel&&d.full&&d.to_rim;
        supports.reserve(2*(d.continuation.size()+1)+(d.limited()?2:0));
    }
};
void check_interference(const TopoDS_Shape& deposit,const TopoDS_Shape& other);
// A chamfer on a bent sheet may identify a continuous run of planar and
// conical flanks. A full, flush half-V fills the gap back to the flat land.
// Clip each exact projection to that land, including its trimmed ends.
WeldRoute bevel_chain(const Support& a,const Support& b,const WeldDefinition& d,TopoDS_Shape& fill,bool preview) {
    if(d.kind!=WeldDefinition::Kind::SingleBevel||d.crown!=0||!d.full||!d.to_rim||!d.continuation.empty())reject(missing);
    const auto& land=a.chain.empty()?a:b;
    const auto& bevel=a.chain.empty()?b:a;
    if(land.face.IsNull()||land.radius||bevel.chain.empty())reject(missing);
    const auto n=land.normal;
    const auto height=[&](gp_Pnt p){return gp_Vec(land.origin,p).Dot(n);};
    WeldRoute frame;
    double gap=0,top=0,slope=0;
    for(const auto& f:bevel.chain) {
        BRepAdaptor_Surface surface(f);
        if(surface.GetType()!=GeomAbs_Plane&&
           !(surface.GetType()==GeomAbs_Cone&&surface.Cone().Axis().Direction().IsParallel(gp_Dir(n),1e-9)))reject(missing);
        gp_Pnt p;gp_Vec du,dv;
        surface.D1((surface.FirstUParameter()+surface.LastUParameter())/2,
                   (surface.FirstVParameter()+surface.LastVParameter())/2,p,du,dv);
        auto normal=du.Crossed(dv).Normalized();
        if(f.Orientation()==TopAbs_REVERSED)normal.Reverse();
        const double cosine=-n.Dot(normal);
        if(cosine<=tol||cosine>=1-tol)reject(bad_fit);
        const auto across=(normal+n*cosine).Normalized();
        const auto ratio=normal.Dot(across)/cosine;
        double low=std::numeric_limits<double>::max(),high=-low;
        for(TopExp_Explorer it(f,TopAbs_EDGE);it.More();it.Next()) {
            BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
            if(c.GetType()!=GeomAbs_Line&&
               !(c.GetType()==GeomAbs_Circle&&c.Circle().Axis().Direction().IsParallel(gp_Dir(n),1e-9)))reject(bad_fit);
            for(double t:{c.FirstParameter(),c.LastParameter()}) {
                const auto h=height(c.Value(t));
                low=std::min(low,h);high=std::max(high,h);
            }
        }
        if(low<-tol||high-low<=tol)reject(bad_fit);
        if(!slope) {
            gap=std::max(0.,low);top=high;slope=ratio;
            frame.first=vec(n.XYZ());
        } else if(std::abs(low-gap)>tol||std::abs(high-top)>tol||std::abs(slope-ratio)>tol)reject(bad_fit);
    }
    if(!preview) {
        const auto reach=top+1.;
        const auto stock=BRepPrimAPI_MakePrism(land.face,n*reach).Shape();
        for(const auto& f:bevel.chain) {
            const auto piece=common(BRepPrimAPI_MakePrism(f,-n*reach).Shape(),stock);
            if(volume(piece)<=tol*tol||area(common(piece,f))<=tol*tol)reject(bad_fit);
            if(fill.IsNull())fill=piece;
            else {
                check_interference(fill,piece);
                BRepAlgoAPI_Fuse join(fill,piece);
                if(!join.IsDone()||join.HasErrors())reject(bad_fit);
                fill=join.Shape();
            }
        }
        TopExp_Explorer solid(fill,TopAbs_SOLID);
        if(!solid.More()||!BRepCheck_Analyzer(fill).IsValid())reject(bad_fit);
        solid.Next();if(solid.More())reject(disconnected);
    }
    frame.gap=gap;frame.slopes[1]=slope;frame.limit=(top-gap)/slope;
    // The projected root length comes from analytic line and circle edges.
    // The stored polyline is strictly the display outline of this deposit.
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> edges;
    if(preview) {
        for(const auto& f:bevel.chain)TopExp::MapShapes(f,TopAbs_EDGE,edges);
    } else TopExp::MapShapes(fill,TopAbs_EDGE,edges);
    for(int k=1;k<=edges.Extent();++k) {
        const auto e=TopoDS::Edge(edges(k));if(BRep_Tool::Degenerated(e))continue;
        BRepAdaptor_Curve curve(e);
        const double start=curve.FirstParameter(),end=curve.LastParameter();
        const auto from=curve.Value(start);
        if(std::abs(height(from)-gap)<tol&&std::abs(height(curve.Value(end))-gap)<tol&&
           std::abs(height(curve.Value((start+end)/2))-gap)<tol) {
            if(!frame.span) {
                gp_Pnt point;gp_Vec t;
                curve.D1(start,point,t);t.Normalize();
                frame.start=vec(point.Translated(-n*gap).XYZ());
                frame.tangent=vec(t.XYZ());frame.second=vec(t.Crossed(n).Normalized().XYZ());
            }
            frame.span+=GCPnts_AbscissaPoint::Length(curve);
        }
        auto& line=frame.outline.emplace_back();
        const int steps=curve.GetType()==GeomAbs_Line?1:32;
        for(int i=0;i<=steps;++i)line.push_back(vec(curve.Value(start+(end-start)*i/steps).XYZ()));
        if(preview) {
            // Project the authored wire onto the land for interaction.
            // Trimming, joining and volume validation belong to confirmation.
            auto projected=line;
            for(auto& q:projected)q=vec(point(q).Translated(-n*height(point(q))).XYZ());
            const auto first=line.front(),last=line.back();
            frame.outline.push_back({first,projected.front()});
            frame.outline.push_back({last,projected.back()});
            frame.outline.push_back(std::move(projected));
        }
    }
    if(frame.span<=tol)reject(bad_fit);
    return frame;
}
WeldRoute connected_route(WeldInputs& inputs,const WeldDefinition& d,bool preview=false) {
    const auto& left=inputs.get(d.faces[0]);
    const auto& right=inputs.get(d.faces[1]);
    if(!left.chain.empty()||!right.chain.empty())return bevel_chain(left,right,d,inputs.bevel_fill,preview);
    auto root=route(left,right,d);
    if(d.kind==WeldDefinition::Kind::SingleBevel&&!d.continuation.empty()) {
        const auto& other=d.continuation.front();
        if(!d.full||d.continuation.size()!=1||!d.pointed.empty()||other[0]!=d.faces[0]||
           !other[1].same_part(d.faces[1])||other[1]==d.faces[1])reject(disconnected);
        const auto& bevel=inputs.get(other[1]);
        if(!bevel.chain.empty())reject(disconnected);
        root.following.push_back(groove_route(left,bevel,d));
        if(!weld_both_sides(root))reject(disconnected);
        return root;
    }
    if(d.kind!=WeldDefinition::Kind::Fillet) {
        if(!d.continuation.empty()&&(!d.full||d.kind!=WeldDefinition::Kind::FlareBevel))reject(disconnected);
        std::set<std::pair<std::string,std::string>> seen;
        for(const auto& pair:d.continuation) {
            if(!seen.emplace(pair[1].owner,pair[1].key).second||pair[0]!=d.faces[0]||!pair[1].same_part(d.faces[1])||pair[1]==d.faces[1])reject(disconnected);
            root.following.push_back(route(inputs.get(pair[0]),inputs.get(pair[1]),d));
        }
        return root;
    }
    auto end=endpoint(root);
    for(const auto& pair:d.continuation) {
        for(unsigned j=0;j<2;++j)if(!pair[j].same_part(d.faces[j]))reject(disconnected);
        auto next=route(inputs.get(pair[0]),inputs.get(pair[1]),d);
        if(d.full&&d.continuation.size()==1&&d.pointed.empty()&&
           (pair[0]==d.faces[0]||pair[1]==d.faces[1])&&!touches(end,point(next.start))) {
            root.following.push_back(std::move(next));
            if(!weld_both_sides(root))reject(disconnected);
            return root;
        }
        if(!touches(end,point(next.start))||touches(end,point(root.start)))reject(disconnected);
        for(const auto& old:root.following)if(touches(point(old.start),end))reject(disconnected);
        end=endpoint(next);
        root.following.push_back(std::move(next));
    }
    root.closed=touches(end,point(root.start));
    return root;
}

struct Corner {
    gp_Ax1 pivot;
    double angle{};
    bool pointed{};
};
std::optional<Corner> corner(const WeldDefinition& d,const WeldRoute& a,const WeldRoute& b,unsigned i) {
    auto from=axis(a.tangent);
    if(a.angle>0)from.Rotate(revolution(a),a.angle);
    const auto to=axis(b.tangent);
    if((from-to).Magnitude()<=tol)return {};
    const auto cross=from.Crossed(to);
    if(cross.Magnitude()<=tol)reject(corner_error);
    const double angle=from.Angle(to);
    const gp_Ax1 pivot(endpoint(a),gp_Dir(cross));
    for(auto [in,out]:{std::pair{a.first,b.first},std::pair{a.second,b.second}}) {
        auto dir=axis(in);
        if(a.angle>0)dir.Rotate(revolution(a),a.angle);
        if((dir.Rotated(pivot,angle)-axis(out)).Magnitude()>tol)reject(corner_error);
    }
    return Corner{pivot,angle,std::ranges::find(d.pointed,i)!=d.pointed.end()};
}
TopoDS_Shape corner_solid(const Corner& join,const TopoDS_Face& profile,const WeldRoute& next,double reach) {
    if(!join.pointed)return BRepPrimAPI_MakeRevol(profile,join.pivot,-join.angle).Shape();
    const auto t=axis(next.tangent);
    const auto previous=t.Rotated(join.pivot,-join.angle);
    const auto p=join.pivot.Location();
    const auto bisector=(previous+t).Normalized();
    const double length=reach*(1.+std::tan(join.angle*.5));
    const auto split=BRepBuilderAPI_MakeFace(gp_Pln(p,gp_Dir(bisector))).Face();
    const auto half=[&](gp_Vec extrusion,TopoDS_Face face) {
        const auto shape=BRepPrimAPI_MakePrism(face,extrusion*length).Shape();
        const auto limit=BRepPrimAPI_MakeHalfSpace(split,p.Translated(-extrusion)).Solid();
        return common(shape,limit);
    };
    gp_Trsf turn;turn.SetRotation(join.pivot,-join.angle);
    const auto left=half(previous,TopoDS::Face(profile.Moved(TopLoc_Location(turn))));
    const auto right=half(-t,profile);
    BRepAlgoAPI_Fuse joined(left,right);
    if(!joined.IsDone()||joined.HasErrors())reject(corner_error);
    return joined.Shape();
}

// End planes belong to the primary route. A return run on the other
// side of a rib can have the opposite tangent, so clip in physical space.
std::pair<double,double> limited_range(const WeldRoute& root,gp_Pnt p,gp_Vec t,double span) {
    double first=0,last=span;
    for(unsigned i=0;i<2;++i)if(const auto& plane=root.end_planes[i]) {
        const auto n=axis(plane->normal);
        const auto dot=n.Dot(t);
        if(std::abs(dot)<1e-10)reject(bad_limit);
        double at=gp_Vec(p,point(plane->origin)).Dot(n)/dot;
        if(!std::isfinite(at))reject(bad_limit);
        const bool start=(axis(root.tangent).Dot(t)>0)==(i==0);
        if(start)first=std::max(first,at);else last=std::min(last,at);
    }
    if(last-first<=tol)reject(bad_limit);
    return {first,last};
}
WeldEndPlane limit_plane(WeldInputs& inputs,const WeldLimit& ref,const WeldRoute& root) {
    const auto t=axis(root.tangent);
    const auto p=point(root.start);
    if(ref.planar()) {
        const auto& support=inputs.get(ref);
        if(support.radius||!support.chain.empty())reject(bad_limit);
        const auto dot=support.normal.Dot(t);
        if(std::abs(dot)<1e-10)reject(bad_limit);
        if(ref.mode==WeldLimit::Mode::TrimToPlane)return {vec(support.origin.XYZ()),vec(support.normal.XYZ())};
        const auto at=gp_Vec(p,support.origin).Dot(support.normal)/dot;
        return {vec(p.Translated(t*at).XYZ()),root.tangent};
    }
    const auto [source,transform]=weld_part(inputs.doc,ref);
    using Id=kernel::CalculatedTopologyReference;
    const bool vertex=ref.mode==WeldLimit::Mode::Vertex;
    const auto id=vertex?Id{kernel::VertexReference{ref.owner,ref.key,{}}}:Id{kernel::EdgeReference{ref.owner,ref.key,{}}};
    kernel::CalculatedBodyTopology native;
    try{native=kernel::read_calculated_body_topology(source->calculated_source.get(),{id});}
    catch(const std::exception&){reject(missing);}
    if(native.referenced_shapes.size()!=1||native.referenced_shapes.front().size()!=1)reject(missing);
    const auto& shape=native.referenced_shapes.front().front();
    if(vertex) {
        const auto v=BRep_Tool::Pnt(TopoDS::Vertex(shape)).Transformed(transform);
        return {vec(v.XYZ()),root.tangent};
    }
    const BRepAdaptor_Curve edge(TopoDS::Edge(shape));
    if(edge.GetType()!=GeomAbs_Line)reject(bad_limit);
    const auto a=edge.Value(edge.FirstParameter()).Transformed(transform);
    const auto b=edge.Value(edge.LastParameter()).Transformed(transform);
    // Minimise squared distance from the finite edge to the weld axis in
    // the transverse plane. Reject an ambiguous parallel edge.
    const gp_Vec ab(a,b);
    const auto transverse=ab-t*ab.Dot(t);
    if(transverse.SquareMagnitude()<=std::max(tol*tol,1e-20*ab.SquareMagnitude()))reject(bad_limit);
    const auto u=std::clamp(gp_Vec(a,p).Dot(transverse)/transverse.SquareMagnitude(),0.,1.);
    return {vec(a.Translated(ab*u).XYZ()),root.tangent};
}
void resolve_limits(WeldInputs& inputs,const WeldDefinition& d,WeldRoute& root) {
    if(!d.limited())return;
    if(!d.full||d.resistance()||(d.kind==WeldDefinition::Kind::Butt&&d.to_rim)||
       root.angle>0||root.closed||!root.outline.empty()||
       (!root.following.empty()&&!weld_both_sides(root)))reject(bad_limit);
    const auto suppressed=inputs.doc.effectively_suppressed_occurrences();
    for(unsigned i=0;i<2;++i)if(const auto& ref=d.end_faces[i]) {
        if(suppressed.contains(ref->occurrence))reject(bad_limit);
        const auto plane=limit_plane(inputs,*ref,root);
        root.end_planes[i]=plane;
        const auto n=axis(plane.normal);
        const auto at=gp_Vec(point(root.start),point(plane.origin)).Dot(n)/n.Dot(axis(root.tangent));
        if(at<-tol||at>root.span+tol)reject(bad_limit);
    }
    limited_range(root,point(root.start),axis(root.tangent),root.span);
    for(const auto& leg:root.following)limited_range(root,point(leg.start),axis(leg.tangent),leg.span);
}
TopoDS_Shape clip_to_ends(TopoDS_Shape shape,const WeldRoute& root) {
    for(unsigned i=0;i<2;++i)if(const auto& plane=root.end_planes[i]) {
        const auto base=point(plane->origin);
        const auto split=BRepBuilderAPI_MakeFace(gp_Pln(base,gp_Dir(axis(plane->normal)))).Face();
        const auto keep=base.Translated(axis(root.tangent)*(i?-1.:1.));
        shape=common(shape,BRepPrimAPI_MakeHalfSpace(split,keep).Solid());
    }
    return shape;
}

struct Section {
    std::vector<gp_Pnt> profile;
    gp_Pnt crown;
    std::array<std::optional<gp_Pnt>,2> sides;
    gp_Vec along;
};
std::vector<Section> sections(const WeldDefinition& d,const WeldRoute& r) {
    if(d.to_rim) {
        if((!d.is_flare()&&!d.is_groove())||r.limit<=tol)reject(bad_fit);
        auto depth=d;depth.to_rim=false;depth.size=r.limit;
        return sections(depth,r);
    }
    if(r.angle>0&&!d.full)reject(bad_route);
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
    if(d.reverse&&!d.full){root.Translate(t*r.span);t.Reverse();}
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
    if(!d.is_flare()&&!d.is_groove()&&(std::abs(d.crown)>width/2||width<=tol))reject(bad_fit);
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
        if(d.is_flare()||d.is_groove()) {
            const auto side=[&](unsigned index) {
                const double radius=r.radii[index];
                const auto foot=index?p.Translated(u*r.gap):p;
                if(d.is_groove()) {
                    if(d.size>r.limit+tol)reject(bad_fit);
                    return foot.Translated(v*d.size+(index?u:-u)*(d.size*r.slopes[index]));
                }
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
        } else if(fillet&&r.radii[1]>0) {
            // The flat cap is the 45-degree line at distance a from the
            // actual rib corner. Intersect it with the near cylinder arc.
            const double radius=r.radii[1],x=r.depth;
            if(x>=radius||r.gap>=d.size)reject(bad_fit);
            const double y=std::sqrt(radius*radius-x*x);
            const double sum=x+y+r.gap+leg;
            const double disc=2*radius*radius-sum*sum;
            if(disc<=tol*tol)reject(bad_fit);
            const double toe_x=(sum-std::sqrt(disc))/2;
            if(toe_x<=x+tol)reject(bad_fit);
            const auto centre=p.Translated(-u*x-v*(y+r.gap));
            const auto foot=p.Translated(-v*r.gap);
            const auto toe=centre.Translated(u*toe_x+v*(sum-toe_x));
            const auto high=p.Translated(v*leg);
            s.profile={high,p};
            if(r.gap>tol)s.profile.push_back(foot);
            s.profile.push_back(toe);
            s.sides[1]=centre.Translated((gp_Vec(centre,foot)+gp_Vec(centre,toe)).Normalized()*radius);
            s.crown=high.Translated(gp_Vec(high,toe)*.5+(u+v).Normalized()*d.crown);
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
// Build intervals on the root curve once. A change of supporting faces
// subdivides the geometry, never the entered pitch or number of welds.
struct Deposit {
    unsigned index;
    WeldRoute frame;
    Section section;
    bool joins_next{};
};
std::vector<Deposit> deposits(const WeldDefinition& d,const WeldRoute& root) {
    std::vector<Deposit> result;
    const auto leg=[&](unsigned i)->const WeldRoute&{return i?root.following[i-1]:root;};
    const auto n=1u+unsigned(root.following.size());
    const bool fillet=d.kind==WeldDefinition::Kind::Fillet;
    if(!fillet||d.full) {
        const bool chain=fillet&&!weld_both_sides(root);
        for(unsigned i=0;i<n;++i) {
            const auto& r=leg(i);
            for(auto& s:sections(d,r)) {
                WeldRoute part{r.start,r.tangent,r.first,r.second,r.span,r.gap,r.depth,r.radii};
                part.angle=r.angle;part.axis=r.axis;part.centre=r.centre;
                result.push_back({i,part,std::move(s),chain&&(i+1<n||root.closed)});
            }
        }
        return result;
    }
    const double length=weld_path_length(root),offset=d.start_offset(length);
    if(!d.count||d.count>1000||d.length<=tol||d.size<=tol)
        reject("Check weld size, offset, length, pitch and count.");
    if(d.count>1&&d.pitch<=d.length+tol)
        reject("Enter a positive length. For separate welds the pitch must exceed the length.");
    if(offset<-tol||offset+d.run_length()>length+tol||(root.closed&&d.count>1&&length-d.run_length()<=tol))
        reject("The weld run and offset exceed the available length.");
    auto single=d;
    single.full=true;
    unsigned i=0;
    double base=0;
    for(unsigned k=0;k<d.count;++k) {
        const double start=(d.reverse?length-offset-d.run_length():offset)+k*d.pitch;
        const double stop=start+d.length;
        while(i<n&&base+leg(i).span<=start+tol)base+=leg(i++).span;
        while(i<n&&base<stop-tol) {
            const auto& r=leg(i);
            const double begin=std::max(start-base,0.);
            const double end=std::min(stop-base,r.span);
            const auto direction=[&](Vec3 v){
                return r.angle>0?vec(axis(v).Rotated(revolution(r),r.angle*begin/r.span).XYZ()):v;
            };
            WeldRoute part{vec(travel(r,point(r.start),begin/r.span).XYZ()),
                direction(r.tangent),direction(r.first),direction(r.second),end-begin};
            part.centre=r.centre;part.axis=r.axis;part.angle=r.angle*(end-begin)/r.span;
            const bool more=stop>base+r.span+tol;
            result.push_back({i,part,sections(single,part).front(),more});
            if(!more)break;
            base+=r.span;++i;
        }
    }
    if(result.empty())reject(bad_fit);
    return result;
}

// A tube end may have rounded shoulders. The root still spans the full
// width but the toe can be shorter. Only allow end trims, never bridge
// a hole, a disconnected contact or a missing toe.
void check_end_patch(const TopoDS_Shape& patch,const gp_Pnt& toe,const gp_Vec& along) {
    TopExp_Explorer faces(patch,TopAbs_FACE);
    if(!faces.More())reject(bad_fit);
    const auto face=faces.Current();
    faces.Next();if(faces.More())reject(bad_fit);
    TopExp_Explorer wires(face,TopAbs_WIRE);
    if(!wires.More())reject(bad_fit);
    wires.Next();if(wires.More())reject(bad_fit);
    const auto edge=BRepBuilderAPI_MakeEdge(toe,toe.Translated(along)).Edge();
    const auto spans=lines(common(edge,face));
    if(spans.size()!=1||spans.front().a.Distance(spans.front().b)<=tol)reject(bad_fit);
}
TopoDS_Shape prism(const Section& s,const Support& a,const Support& b,const WeldDefinition& d,
                   const WeldRoute& r,TopoDS_Face& profile,const WeldRoute& root) {
    const bool crowned=d.crown!=0,flat_to_round=d.kind==WeldDefinition::Kind::FlareBevel;
    auto land=a.face;
    if(d.to_rim&&flat_to_round) {
        land=BRepBuilderAPI_MakeFace(BRepAdaptor_Surface(a.face).Plane(),BRepTools::OuterWire(a.face),true).Face();
    }
    const auto sweep=[&](const TopoDS_Shape& section) -> TopoDS_Shape {
        if(r.angle>0)return BRepPrimAPI_MakeRevol(section,revolution(r),r.angle).Shape();
        return BRepPrimAPI_MakePrism(section,s.along).Shape();
    };
    const auto& p=s.profile;
    BRepBuilderAPI_MakeWire wire;
    bool trim_ends=false;
    for(std::size_t i=1;i<p.size();++i) {
        const auto middle=i==1?s.sides[0]:i==p.size()-1?s.sides[1]:std::nullopt;
        const auto edge=middle?BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(p[i-1],*middle,p[i]).Value()).Edge():
            BRepBuilderAPI_MakeEdge(p[i-1],p[i]).Edge();
        wire.Add(edge);
        if(i==1||i==p.size()-1) {
            const auto strip=clip_to_ends(sweep(edge),root);
            const double contact=area(strip);
            if(contact<=tol*tol)reject(bad_fit);
            const auto covered=common(strip,i==1?land:b.face);
            if(std::abs(area(covered)-contact)>1e-7*std::max(1.,contact)) {
                if(!flat_to_round||i!=1)reject(bad_fit);
                check_end_patch(covered,p.front(),s.along);
                trim_ends=true;
            }
        }
    }
    if(crowned)wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(p.back(),s.crown,p.front()).Value()).Edge());
    else wire.Add(BRepBuilderAPI_MakeEdge(p.back(),p.front()).Edge());
    const auto face=BRepBuilderAPI_MakeFace(wire.Wire(),true).Face();
    profile=face;
    auto solid=sweep(face);
    if(trim_ends) {
        // Project the exact trimmed end normal to its plane. Keep the
        // cylindrical side and the authored cap, including a nonzero gap.
        const double reach=gp_Vec(p.front(),p.back()).Magnitude()+b.radius+1.;
        const auto limit=BRepPrimAPI_MakePrism(land,a.normal*reach).Shape();
        const auto clipped=common(solid,limit);
        TopExp_Explorer pieces(clipped,TopAbs_SOLID);
        if(!pieces.More())reject(bad_fit);
        solid=pieces.Current();
        pieces.Next();if(pieces.More())reject(bad_fit);
    }
    if(d.limited()) {
        const auto clipped=clip_to_ends(solid,root);
        TopExp_Explorer pieces(clipped,TopAbs_SOLID);
        if(!pieces.More())reject(bad_limit);
        solid=pieces.Current();pieces.Next();
        if(pieces.More())reject(bad_limit);
    }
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

static WeldEdgeInput weld_edge_at(const assembly::PartOccurrence& part,const kernel::ViewerEdge& pick,const gp_Trsf& transform) try {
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

WeldEdgeInput weld_edge_input(const assembly::PartOccurrence& part,const kernel::ViewerEdge& pick) {
    return weld_edge_at(part,pick,placement(part.placement));
}
WeldEdgeInput weld_edge_input(const assembly::AssemblyDocument& doc,const assembly::WeldFace& ref,
                              const kernel::ViewerEdge& pick) {
    const auto [part,transform]=weld_part(doc,ref);
    auto result=weld_edge_at(*part,pick,transform);
    for(auto& face:result.faces) {
        face.occurrence=ref.occurrence;
        face.pattern_path=ref.pattern_path;
    }
    return result;
}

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

bool weld_both_sides(const assembly::WeldRoute& a) {
    if(a.closed||a.angle>0||a.following.size()!=1)return false;
    const auto& b=a.following.front();
    if(b.angle>0||std::abs(a.span-b.span)>tol)return false;
    if(a.radii[1]!=b.radii[1]||a.radii[0]!=b.radii[0])return false;
    if(a.slopes[1]>0||b.slopes[1]>0) {
        // Both bevels share the same straight land and longitudinal extent.
        // Their opening directions face away from the intervening root.
        const auto across=gp_Vec(point(a.start),point(b.start));
        const auto opening=axis(a.second);
        return a.slopes[0]==0&&b.slopes[0]==0&&a.slopes[1]>0&&b.slopes[1]>0&&
               (axis(a.first)-axis(b.first)).Magnitude()<=tol&&
               (axis(a.tangent)-axis(b.tangent)).Magnitude()<=tol&&
               (opening+axis(b.second)).Magnitude()<=tol&&
               across.Crossed(opening).Magnitude()<=tol&&across.Dot(opening)<=tol;
    }
    if((axis(a.tangent)+axis(b.tangent)).Magnitude()>tol)return false;
    const auto across=gp_Vec(point(a.start),endpoint(b));
    if(across.Magnitude()<=tol)return false;
    const auto delta=across.Normalized();
    const auto opposed=[&](Vec3 u,Vec3 v,Vec3 p,Vec3 q){
        return (axis(u)+delta).Magnitude()<=tol&&(axis(v)-delta).Magnitude()<=tol&&
               (axis(p)-axis(q)).Magnitude()<=tol;
    };
    return opposed(a.first,b.first,a.second,b.second)||opposed(a.second,b.second,a.first,b.first);
}

double weld_path_length(const assembly::WeldRoute& r) {
    const auto length_of=[&](const WeldRoute& leg) {
        if(!r.end_planes[0]&&!r.end_planes[1])return leg.span;
        const auto [a,b]=limited_range(r,point(leg.start),axis(leg.tangent),leg.span);
        return b-a;
    };
    double length=length_of(r);
    for(const auto& part:r.following)length+=length_of(part);
    return length;
}

kernel::Vec3 weld_end(const assembly::WeldRoute& r){return vec(endpoint(r).XYZ());}

assembly::WeldDefinition weld_perimeter(const assembly::AssemblyDocument& doc,const assembly::WeldDefinition& source) try {
    if(source.kind!=WeldDefinition::Kind::Fillet||source.limited())reject(disconnected);
    auto d=source;d.full=true;
    WeldInputs inputs(doc,d);
    auto path=connected_route(inputs,d);
    if(path.closed)return d;
    auto end=endpoint(path.following.empty()?path:path.following.back());
    // Try both sides. A perimeter follows a connected chain of neighbouring
    // faces on one occurrence while the other supplies the common land.
    for(unsigned side:{0u,1u}) {
        auto trial=d;
        const auto& base=inputs.get(d.faces[1-side]);
        if(base.radius)continue;
        const auto [part,transform]=weld_part(doc,d.faces[side]);
        const auto topology=kernel::calculated_topology(part->calculated_source.get());
        const TopLoc_Location loc(transform);
        struct Candidate {WeldFace ref;TopoDS_Face face;Bnd_Box bounds;};
        std::vector<Candidate> candidates;
        for(const auto& [shape,ref]:topology.faces) {
            if(shape.ShapeType()!=TopAbs_FACE||!ref.valid())continue;
            auto f=TopoDS::Face(shape.Moved(loc));
            auto key=d.faces[side];key.owner=ref.owner_id;key.key=ref.semantic_key;
            if(key==d.faces[side])continue;
            Bnd_Box bounds;BRepBndLib::AddOptimal(f,bounds,false,false);
            bounds.Enlarge(tol);
            candidates.push_back({key,f,bounds});
        }
        auto tip=end;
        while(trial.continuation.size()<999) {
            std::optional<Pair> chosen;
            gp_Pnt next;
            for(const auto& c:candidates) {
                if(c.bounds.IsOut(tip))continue;
                auto pair=d.faces;pair[side]=c.ref;
                if(std::ranges::find(trial.continuation,pair)!=trial.continuation.end())continue;
                if(chosen&&*chosen==pair)continue;
                std::optional<WeldRoute> segment;
                try {
                    const auto support=resolve(doc,c.ref);
                    segment=side?route(base,support,d):route(support,base,d);
                }catch(const WeldCalculationError&){continue;}
                if(!touches(tip,point(segment->start)))continue;
                if(chosen)reject(disconnected);
                chosen=pair;next=endpoint(*segment);
            }
            if(!chosen)break;
            trial.continuation.push_back(*chosen);
            if(touches(next,point(path.start)))return trial;
            tip=next;
        }
    }
    reject(disconnected);
} catch(const Standard_Failure&){reject(disconnected);}

namespace {
// A seam is the planar union of exact line/arc strokes. Each stroke has two
// parallel offsets and round end caps. No triangulated edge enters FEM.
constexpr auto bad_seam="Select one continuous unbranched path of lines or circular arcs in the contact plane.";
constexpr auto bad_strip="The full seam width must fit on both sheets, clear of holes and other welds.";
struct SeamStroke {
    gp_Pnt a,m,b;
    gp_Vec t0,t1;
    double length{};
    bool circular{};
};
std::vector<SeamStroke> seam_strokes(const AssemblyDocument& doc,const WeldDefinition& d,const WeldRoute& frame) {
    namespace h=document::helical_geometry;
    const auto sketch=std::ranges::find(doc.sketches,d.seam_sketch,&sketcher::Sketch::id);
    const auto* owner=sketch==doc.sketches.end()?nullptr:doc.find_sketch_container(sketch->owner_container_id);
    if(!owner||owner->suppressed||!owner->placement.reference_valid||!doc.history_visible(owner->id)||
       !(d.size>tol)||!std::isfinite(d.size))reject(bad_seam);
    const auto normal=axis(frame.second);
    const auto at=[&](h::P p) {
        const auto q=point(sketch->world_point(p[0],p[1]));
        if(std::abs(gp_Vec(point(frame.start),q).Dot(normal))>tol)reject(bad_seam);
        return q;
    };
    at({0,0});at({1,0});at({0,1});
    const auto profile=sketch->evaluated_profile_sketch();
    const auto active=[](const auto& c){return !c.construction;};
    if(std::ranges::any_of(profile.circles,active)||std::ranges::any_of(profile.ellipses,active)||
       std::ranges::any_of(profile.elliptical_arcs,active)||std::ranges::any_of(profile.bsplines,active))reject(bad_seam);
    std::vector<h::Curve> path;
    try {
        const std::vector<std::string> starts;
        path=h::guide_curves(profile,h::P{},false,true,&starts);
    }catch(const std::exception&){reject(bad_seam);}
    std::vector<SeamStroke> strokes;
    for(const auto& item:path) {
        const auto a=at(item.start),m=at(item.at(.5)),b=at(item.end);
        if(a.Distance(b)<=tol)reject(bad_seam);
        if(std::ranges::any_of(profile.arcs,[&](const auto& arc){return arc.id==item.id;})) {
            const auto arc=GC_MakeArcOfCircle(a,m,b).Value();
            BRepAdaptor_Curve curve(BRepBuilderAPI_MakeEdge(arc).Edge());
            if(curve.Circle().Radius()<=d.size*.5+tol)reject(bad_strip);
            gp_Pnt q;gp_Vec t0,t1;
            curve.D1(curve.FirstParameter(),q,t0);curve.D1(curve.LastParameter(),q,t1);
            strokes.push_back({a,m,b,t0.Normalized(),t1.Normalized(),GCPnts_AbscissaPoint::Length(curve),true});
        }else {
            const auto t=gp_Vec(a,b).Normalized();
            strokes.push_back({a,m,b,t,t,a.Distance(b)});
        }
    }
    return strokes;
}
template<class Emit> void stroke_edges(const SeamStroke& s,const gp_Vec& n,double r,Emit emit) {
    const auto da=n.Crossed(s.t0)*r,db=n.Crossed(s.t1)*r;
    const auto a=s.a.Translated(da),b=s.b.Translated(db),c=s.b.Translated(-db),d=s.a.Translated(-da);
    const auto arc=[&](gp_Pnt p,gp_Pnt m,gp_Pnt q){emit(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(p,m,q).Value()).Edge());};
    if(s.circular) {
        const auto dm=n.Crossed(gp_Vec(s.a,s.b).Normalized())*r;
        arc(a,s.m.Translated(dm),b);
        arc(b,s.b.Translated(s.t1*r),c);
        arc(c,s.m.Translated(-dm),d);
    }else {
        emit(BRepBuilderAPI_MakeEdge(a,b).Edge());
        arc(b,s.b.Translated(s.t1*r),c);
        emit(BRepBuilderAPI_MakeEdge(c,d).Edge());
    }
    arc(d,s.a.Translated(s.t0*(-r)),a);
}
void append_seam_edge(WeldRoute& route,const TopoDS_Edge& edge) {
    BRepAdaptor_Curve curve(edge);
    const int steps=curve.GetType()==GeomAbs_Line?1:48;
    auto& line=route.outline.emplace_back();
    for(int i=0;i<=steps;++i)line.push_back(vec(curve.Value(std::lerp(curve.FirstParameter(),curve.LastParameter(),double(i)/steps)).XYZ()));
}
TopoDS_Shape seam_region(const AssemblyDocument& doc,const WeldDefinition& d,WeldRoute& route,bool preview) {
    const auto strokes=seam_strokes(doc,d,route);
    route.span=0;route.outline.clear();
    TopoDS_Shape strip;
    std::vector<TopoDS_Shape> pieces;
    const bool closed=strokes.front().a.Distance(strokes.back().b)<=tol;
    for(const auto& stroke:strokes) {
        route.span+=stroke.length;
        BRepBuilderAPI_MakeWire wire;
        stroke_edges(stroke,axis(route.second),d.size/2,[&](const TopoDS_Edge& e) {
            if(preview)append_seam_edge(route,e);
            else wire.Add(e);
        });
        if(preview)continue;
        if(!wire.IsDone()||!wire.Wire().Closed())reject(bad_seam);
        const auto patch=BRepBuilderAPI_MakeFace(wire.Wire(),true).Face();
        if(!BRepCheck_Analyzer(patch).IsValid())reject(bad_seam);
        const double expected=stroke.length*d.size+std::numbers::pi*d.size*d.size/4;
        if(std::abs(area(patch)-expected)>tol*expected)reject(bad_seam);
        // Reject non-local self contact. Adjacent caps intentionally overlap.
        for(std::size_t j=0;j+1<pieces.size();++j) {
            if(closed&&j==0&&pieces.size()+1==strokes.size())continue;
            if(area(common(pieces[j],patch))>tol*tol)reject(bad_strip);
        }
        pieces.push_back(patch);
        if(strip.IsNull())strip=patch;
        else {
            BRepAlgoAPI_Fuse joined(strip,patch);
            if(!joined.IsDone()||joined.HasErrors())reject(bad_seam);
            joined.SimplifyResult(true,true);
            strip=joined.Shape();
        }
    }
    if(!preview) {
        TopExp_Explorer face(strip,TopAbs_FACE);
        if(!face.More()||!BRepCheck_Analyzer(strip).IsValid())reject(bad_seam);
        auto result=face.Current();face.Next();if(face.More())reject(bad_seam);
        for(TopExp_Explorer it(result,TopAbs_EDGE);it.More();it.Next())append_seam_edge(route,TopoDS::Edge(it.Current()));
        return result;
    }
    return strip;
}
void check_seam(const TopoDS_Shape& patch,const Support& a,const Support& b) {
    const double expected=area(patch);
    if(!(expected>0))reject(bad_strip);
    for(const auto* sheet:{&a,&b})if(std::abs(area(common(patch,sheet->face))-expected)>tol*expected)reject(bad_strip);
}
void check_resistance_overlap(const AssemblyDocument& doc,const Weld& w,const TopoDS_Shape& patch) {
    const auto& d=w.definition;
    for(const auto& other:doc.welds)if(!other.suppressed&&other.id!=w.id&&other.calculated()&&other.route) {
        const auto& f=other.definition.faces;
        if(!((f[0]==d.faces[0]&&f[1]==d.faces[1])||(f[0]==d.faces[1]&&f[1]==d.faces[0])))continue;
        if(other.definition.is_seam()) {
            auto route=*other.route;
            if(area(common(patch,seam_region(doc,other.definition,route,false)))>tol*tol)reject(bad_strip);
        }else if(d.is_seam()&&other.spots)for(const auto& disc:*other.spots) {
            const gp_Circ circle(gp_Ax2(point(disc.centre),gp_Dir(axis(disc.normal))),disc.radius);
            const auto wire=BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(circle).Edge()).Wire();
            if(area(common(patch,BRepBuilderAPI_MakeFace(wire,true).Face()))>tol*tol)reject(bad_strip);
        }
    }
}
}

assembly::WeldRoute weld_guide(const assembly::AssemblyDocument& doc,const assembly::WeldDefinition& d) try {
    WeldInputs inputs(doc,d);auto frame=connected_route(inputs,d,true);
    resolve_limits(inputs,d,frame);
    if(d.is_seam())seam_region(doc,d,frame,true);
    return frame;
} catch(const Standard_Failure&){reject(bad_route);}

void calculate_weld(const assembly::AssemblyDocument& doc,assembly::Weld& w) try {
    w.trimmed_spots.reset();w.trimmed_solid=false;
    const auto& d=w.definition;
    if(!d.resistance()&&(d.material.empty()||!std::isfinite(d.density_kg_m3)||d.density_kg_m3<=0))
        reject("Choose a weld material with a positive density.");
    if(!std::isfinite(d.size)||!std::isfinite(d.offset)||!std::isfinite(d.length)||
        !std::isfinite(d.pitch)||!std::isfinite(d.crown))reject(invalid);
    const auto suppressed=doc.effectively_suppressed_occurrences();
    if(d.faces[0].same_part(d.faces[1])||suppressed.contains(d.faces[0].occurrence)||
        suppressed.contains(d.faces[1].occurrence))reject(missing);
    WeldInputs inputs(doc,d);
    auto frame=connected_route(inputs,d);
    resolve_limits(inputs,d,frame);
    const auto& a=inputs.get(d.faces[0]);
    const auto& b=inputs.get(d.faces[1]);
    if(d.is_seam()) {
        const auto order=doc.complete_history_order();
        const auto sketch=std::ranges::find(doc.sketches,d.seam_sketch,&sketcher::Sketch::id);
        if(sketch==doc.sketches.end()||std::ranges::find(order,sketch->owner_container_id,&AssemblyDocument::HistoryEntry::id)>=
           std::ranges::find(order,w.id,&AssemblyDocument::HistoryEntry::id))reject(bad_seam);
        const auto patch=seam_region(doc,d,frame,false);
        check_seam(patch,a,b);check_resistance_overlap(doc,w,patch);
        std::ostringstream data;
        BRepTools::Write(patch,data,false,false,TopTools_FormatVersion_CURRENT);
        w.invalidate();w.interface_only=true;w.route=std::move(frame);
        w.seam_patch=std::make_shared<const WeldPatch>(WeldPatch{0,area(patch),data.str()});
        return;
    }
    if(d.is_spot()) {
        auto discs=spot_discs(d,frame);
        for(const auto& disc:discs) {
            const gp_Circ circle(gp_Ax2(point(disc.centre),gp_Dir(axis(disc.normal))),disc.radius);
            const auto edge=BRepBuilderAPI_MakeEdge(circle).Edge();
            const auto wire=BRepBuilderAPI_MakeWire(edge).Wire();
            const auto patch=BRepBuilderAPI_MakeFace(wire,true).Face();
            check_resistance_overlap(doc,w,patch);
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
        w.route=frame;w.solid.reset();w.interface_only=false;
        w.spots=std::make_shared<const std::vector<WeldSpot>>(std::move(discs));
        return;
    }
    TopoDS_Compound deposit;BRep_Builder builder;builder.MakeCompound(deposit);
    const bool whole=d.kind==WeldDefinition::Kind::Butt&&d.to_rim;
    const bool chain=!a.chain.empty()||!b.chain.empty();
    if(chain)builder.Add(deposit,inputs.bevel_fill);
    const auto runs=(whole||chain)?std::vector<Deposit>{}:deposits(d,frame);
    const auto count=runs.size();
    std::vector<TopoDS_Face> profiles(count);
    std::vector<TopoDS_Shape> pieces;
    const auto add=[&](const TopoDS_Shape& piece) {
        if(count>1) {
            for(const auto& prev:pieces)check_interference(piece,prev);
            pieces.push_back(piece);
        }
        builder.Add(deposit,piece);
    };
    if(whole) {
        if(!d.full||d.crown!=0)reject(bad_ends);
        if(frame.gap==0) {
            w.route=frame;w.solid.reset();w.spots.reset();w.interface_only=true;
            return;
        }
        const auto fill=d.blend?blend_ends(a,b):
            BRepPrimAPI_MakePrism(butt_region(a,b,frame.gap),a.normal*frame.gap).Shape();
        if(!BRepCheck_Analyzer(fill).IsValid()||volume(fill)<=1e-12)reject(invalid);
        add(fill);
    }
    for(std::size_t k=0;k<count;++k) {
        const auto& run=runs[k];
        const auto& pair=run.index?d.continuation[run.index-1]:d.faces;
        const bool reverse=d.kind==WeldDefinition::Kind::Fillet&&run.frame.radii[1]>0&&inputs.get(pair[0]).radius>0;
        add(prism(run.section,inputs.get(pair[reverse]),inputs.get(pair[!reverse]),d,run.frame,profiles[k],frame));
    }
    for(std::size_t i=0;i<count;++i)if(runs[i].joins_next) {
        const auto j=(i+1)%count;
        if(const auto join=corner(d,runs[i].frame,runs[j].frame,runs[i].index)) {
            const auto& next=runs[j].frame;
            const auto& profile=runs[j].section.profile;
            const auto reach=profile.front().Distance(profile[1])+std::abs(d.crown);
            const auto extra=corner_solid(*join,profiles[j],next,reach);
            if(!BRepCheck_Analyzer(extra).IsValid()||volume(extra)<=1e-12)reject(corner_error);
            add(extra);
        }
    }
    check_interference(deposit,a.body);check_interference(deposit,b.body);
    for(const auto& other:doc.welds)if(!other.suppressed&&other.id!=w.id&&other.solid)
        check_interference(deposit,kernel::read_calculated_body_shape(other.solid->get()));
    for(const auto& part:doc.components) {
        if(is_skeleton(part)||suppressed.contains(part.occurrence_id)||
            (part.source_kind!=ComponentSourceKind::Pattern&&
            (part.occurrence_id==d.faces[0].occurrence||part.occurrence_id==d.faces[1].occurrence)))continue;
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
    if(d.centred&&!d.full)w.definition.offset=d.start_offset(weld_path_length(frame));
    if(d.to_rim&&(d.is_flare()||d.is_groove()))w.definition.size=frame.limit;
    w.interface_only=false;
    w.spots.reset();w.route=frame;w.solid=kernel::BodySnapshot(std::move(solid));
} catch(const Standard_Failure&){reject(invalid);}

std::vector<assembly::WeldPatch> weld_contact_patches(const assembly::AssemblyDocument& doc,const assembly::Weld& w) try {
    const auto& d=w.definition;
    if(!w.calculated()||!w.route||w.suppressed||d.is_spot())return {};
    WeldInputs inputs(doc,d);
    const auto& a=inputs.get(d.faces[0]);
    const auto& b=inputs.get(d.faces[1]);
    std::vector<assembly::WeldPatch> result;
    const auto append=[&](unsigned side,const TopoDS_Shape& patch) {
        for(TopExp_Explorer it(patch,TopAbs_FACE);it.More();it.Next()) {
            std::ostringstream data;
            BRepTools::Write(it.Current(),data,false,false,TopTools_FormatVersion_CURRENT);
            result.push_back({side,area(it.Current()),data.str()});
        }
    };
    if(d.is_seam()) {
        if(w.seam_patch)return {*w.seam_patch};
        // A saved display outline is never FEM input. Resolve the native rail.
        auto frame=*w.route;
        const auto patch=seam_region(doc,d,frame,false);
        check_seam(patch,a,b);
        append(0,patch);
        return result;
    }
    if(w.trimmed_solid||d.kind!=WeldDefinition::Kind::Butt||d.limited()) {
        if(!w.solid)return {};
        const auto shape=kernel::read_calculated_body_shape(w.solid->get());
        // Intersect the actual deposit with each selected trimmed support.
        // Repeated lands are partitioned only once. Never bond a full Part face.
        for(unsigned side:{0u,1u}) {
            std::set<std::pair<std::string,std::string>> seen;
            const auto collect=[&](const WeldFace& ref,const Support& support) {
                if(!seen.emplace(ref.owner,ref.key).second)return;
                const auto before=result.size();
                if(support.chain.empty())append(side,common(shape,support.face));
                else for(const auto& f:support.chain)append(side,common(shape,f));
                if(result.size()==before)reject(bad_fit);
            };
            collect(d.faces[side],side?b:a);
            for(const auto& pair:d.continuation)if(pair[side]!=d.faces[side])
                collect(pair[side],resolve(doc,pair[side]));
        }
        return result;
    }
    if(!d.to_rim)return {};
    const auto gap=gp_Vec(a.origin,b.origin).Dot(a.normal);
    if(std::abs(gap-w.route->gap)>tol||a.normal.Dot(b.normal)>0||a.normal.Crossed(b.normal).Magnitude()>1e-9)
        reject(bad_ends);
    if(d.blend){append(0,a.face);append(1,b.face);}
    else {
        const auto patch=butt_region(a,b,w.route->gap);
        append(0,patch);
        if(!w.interface_only) {
            gp_Trsf move;move.SetTranslation(a.normal*w.route->gap);
            append(1,patch.Moved(TopLoc_Location(move)));
        }
    }
    if(result.empty())reject(bad_ends);
    return result;
} catch(const Standard_Failure&){reject(bad_ends);}

// Resolve the weld on the two original supports at its input boundary.
// Subtract the same exact tools used for the selected Part occurrences.
static void calculate_cut_weld(assembly::AssemblyDocument& doc,assembly::Weld& weld) try {
    std::vector<const assembly::AssemblyCut*> cuts;
    for(const auto& cut:doc.cuts)
        if(!cut.definition.suppressed&&cut.calculated_tool&&
           std::ranges::find(cut.target_occurrence_ids,weld.id)!=cut.target_occurrence_ids.end())
            cuts.push_back(&cut);
    if(cuts.empty()){calculate_weld(doc,weld);return;}
    {
        struct Restore {
            std::vector<std::pair<kernel::BodySnapshot*,kernel::BodySnapshot>> saved;
            ~Restore(){for(auto& [slot,value]:saved)*slot=std::move(value);}
        } restore;
        const auto& inputs=cuts.front()->input_component_bodies;
        for(auto& item:doc.components)if(const auto it=inputs.find(item.occurrence_id);it!=inputs.end()){
            restore.saved.emplace_back(&item.calculated_source,item.calculated_source);
            item.calculated_source=it->second;
        }
        calculate_weld(doc,weld);
    }
    const auto trim=[&](TopoDS_Shape shape){
        for(const auto* cut:cuts) {
            const auto tool=kernel::read_calculated_body_shape(cut->calculated_tool->get());
            BRepAlgoAPI_Cut op;
            NCollection_List<TopoDS_Shape> objects,tools;
            objects.Append(shape);tools.Append(tool);
            op.SetArguments(objects);op.SetTools(tools);op.SetNonDestructive(true);op.Build();
            if(!op.IsDone()||op.HasErrors()||op.Shape().IsNull())reject(invalid);
            shape=op.Shape();
            if(!TopExp_Explorer(shape,TopAbs_FACE).More())break;
        }
        return shape;
    };
    if(weld.solid) {
        const auto result=trim(kernel::read_calculated_body_shape(weld.solid->get()));
        if(TopExp_Explorer(result,TopAbs_SOLID).More())
            weld.solid=kernel::BodySnapshot(kernel::make_weld_result(result,weld.id));
        else weld.solid.reset();
        weld.trimmed_solid=true;
    }else if(weld.spots) {
        auto patches=std::make_shared<std::vector<assembly::WeldPatch>>();
        weld.route->outline.clear();
        for(const auto& disc:*weld.spots){
            const auto circle=gp_Circ(gp_Ax2(point(disc.centre),gp_Dir(axis(disc.normal))),disc.radius);
            const auto wire=BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(circle).Edge()).Wire();
            const auto result=trim(BRepBuilderAPI_MakeFace(wire,true).Face());
            for(TopExp_Explorer f(result,TopAbs_FACE);f.More();f.Next()){
                const auto& face=f.Current();
                if(area(face)<=tol*tol)continue;
                std::ostringstream data;
                BRepTools::Write(face,data,false,false,TopTools_FormatVersion_CURRENT);
                patches->push_back({0,area(face),data.str()});
                for(TopExp_Explorer e(face,TopAbs_EDGE);e.More();e.Next())
                    append_seam_edge(*weld.route,TopoDS::Edge(e.Current()));
            }
        }
        weld.trimmed_spots=std::move(patches);
        weld.spots=std::make_shared<const std::vector<assembly::WeldSpot>>();
    }else reject(invalid);
} catch(const Standard_Failure&){reject(invalid);}

void regenerate_welds(assembly::AssemblyDocument& doc) {
    if(doc.welds.empty())return;
    for(auto& weld:doc.welds)weld.invalidate();
    for(auto& weld:doc.welds)if(!weld.suppressed) {
        try{calculate_cut_weld(doc,weld);}
        catch(const std::invalid_argument&){weld.invalidate();}
        catch(const std::runtime_error&){weld.invalidate();}
    }
}

std::vector<assembly::WeldContacts> weld_contacts(const assembly::Weld& weld) {
    std::vector<assembly::WeldContacts> result;
    // The FEM strip contract is planar. A chord cannot represent a curved bond.
    if(weld.suppressed||weld.trimmed_solid||!weld.solid||!weld.route||weld.definition.is_flare()||
       weld.definition.limited()||weld.definition.to_rim||weld.route->angle>0||weld.route->radii[1]>0||!weld.definition.continuation.empty())return result;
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
        if(w.trimmed_spots)return spot_wires(w);
        if(w.definition.is_spot())return spot_wires(spot_discs(w.definition,*w.route),w.id);
        if(w.definition.is_seam()||(w.definition.kind==WeldDefinition::Kind::Butt&&w.definition.to_rim)||
           (w.definition.is_groove()&&!w.route->outline.empty())) {
            for(const auto& line:w.route->outline) {
                kernel::ViewerEdge edge;edge.points=line;edge.display_owner_id=w.id;
                edges.push_back(std::move(edge));
            }
            return edges;
        }
        const auto runs=deposits(w.definition,*w.route);
        const auto sweep=[&](gp_Pnt q,auto position,double angle) {
            const int steps=std::max(1,int(std::ceil(angle*32)));
            auto from=position(q,0.);
            for(int i=1;i<=steps;++i) {
                const auto to=position(q,double(i)/steps);
                if(!touches(from,to))add(from,to);
                from=to;
            }
        };
        for(std::size_t k=0;k<runs.size();++k) {
            const auto& run=runs[k];
            const auto& s=run.section;
            const auto& p=s.profile;
            const auto move=[&](gp_Pnt q,double f){
                if(run.frame.angle>0)return travel(run.frame,q,f);
                if(!w.definition.limited())return q.Translated(s.along*f);
                const auto t=s.along.Normalized();
                const auto [a,b]=limited_range(*w.route,q,t,s.along.Magnitude());
                return q.Translated(t*(a+f*(b-a)));
            };
            for(const auto& q:p)sweep(q,move,run.frame.angle);
            if(run.joins_next) {
                const auto& next=runs[(k+1)%runs.size()];
                if(const auto join=corner(w.definition,run.frame,next.frame,run.index)) {
                    const auto rotate=[&](gp_Pnt q,double f){return q.Rotated(join->pivot,-join->angle*f);};
                    const auto t=axis(next.frame.tangent);
                    const auto bisector=(t+t.Rotated(join->pivot,-join->angle)).Normalized();
                    for(const auto& q:next.section.profile) {
                        if(join->pointed) {
                            const auto delta=gp_Vec(join->pivot.Location(),q).Dot(bisector)/t.Dot(bisector);
                            if(std::abs(delta)>tol) {
                                auto tip=q.Translated(-t*delta);
                                add(q,tip);add(tip,rotate(q,1.));
                            }
                        }else sweep(q,rotate,join->angle);
                    }
                }
            }
            for(double f:{0.,1.}) {
                const auto draw=[&](gp_Pnt a,gp_Pnt b,const std::optional<gp_Pnt>& mid) {
                    if(!mid){add(move(a,f),move(b,f));return;}
                    const auto arc=GC_MakeArcOfCircle(a,*mid,b).Value();
                    auto prev=move(a,f);
                    for(int i=1;i<=24;++i) {
                        auto next=move(arc->Value(arc->FirstParameter()+(arc->LastParameter()-arc->FirstParameter())*i/24.),f);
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
