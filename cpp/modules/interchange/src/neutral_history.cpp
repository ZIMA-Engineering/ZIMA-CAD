#include "history_recovery.hpp"
#include "../proe_neutral/reader.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <TopoDS.hxx>
#include <gp_Quaternion.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <sstream>

namespace zima::interchange::recovery {
namespace {
using namespace proe_neutral;
constexpr double tol=1e-7;
gp_Vec vec(const Point& p) {return {p[0],p[1],p[2]};}

struct Frame {
    gp_Vec o,x,y,z;
    double width{},height{},depth{};
    Placement placement;
    gp_Vec local(const Point& a) const {
        auto d=vec(a)-o;
        return {x.Dot(d),y.Dot(d),z.Dot(d)};
    }
};

// Match a unique straight generator of the pre-fillet solid using its exact
// native curve. The locator is only used to read its existing persistent ID.
kernel::EdgeReference corner(const kernel::BodyResult& body, const Frame& frame,
        double x,double y) {
    auto a=frame.o+frame.x*x+frame.y*y;
    auto b=a+frame.z*frame.depth;
    std::istringstream input(body.kernel_shape.get());
    BRepTools_ShapeSet set(false);
    set.Read(input);
    require(input.good() && body.kernel_placements.empty());
    std::optional<kernel::EdgeReference> match;
    for(const auto& edge:body.kernel_edges) {
        TopoDS_Shape shape;
        std::istringstream address(edge.locator);
        set.Read(shape,address);
        require(!shape.IsNull() && shape.ShapeType()==TopAbs_EDGE);
        BRepAdaptor_Curve curve(TopoDS::Edge(shape));
        if(curve.GetType()!=GeomAbs_Line) continue;
        auto p=curve.Value(curve.FirstParameter()), q=curve.Value(curve.LastParameter());
        auto same=[&](gp_Pnt p,gp_Pnt q){return p.Distance(gp_Pnt(a.XYZ()))<tol && q.Distance(gp_Pnt(b.XYZ()))<tol;};
        if(!same(p,q) && !same(q,p)) continue;
        require(!match && edge.reference.valid());
        match=edge.reference;
    }
    require(match.has_value());
    return *match;
}

Frame boxFrame(const std::vector<const Surface*>& faces) {
    require(faces.size()==6);
    auto& cap=*faces.front();
    Frame f{vec(cap.origin),vec(cap.x),vec(cap.y),vec(cap.z)};
    require((f.x.Crossed(f.y)-f.z).Magnitude()<tol);
    std::array<std::vector<double>,3> distances;
    for(const auto* face:faces) {
        require(face->kind=="plane");
        auto p=f.local(face->origin);
        auto n=vec(face->z);
        if(n.Crossed(f.x).Magnitude()<tol) distances[0].push_back(p.X());
        else if(n.Crossed(f.y).Magnitude()<tol) distances[1].push_back(p.Y());
        else if(n.Crossed(f.z).Magnitude()<tol) distances[2].push_back(p.Z());
        else require(false);
    }
    for(auto& d:distances) {
        require(d.size()==2);
        std::sort(d.begin(),d.end());
        require(d.back()-d.front()>tol);
    }
    f.o+=f.x*distances[0][0]+f.y*distances[1][0]+f.z*distances[2][0];
    f.width=distances[0][1]-distances[0][0];
    f.height=distances[1][1]-distances[1][0];
    f.depth=distances[2][1]-distances[2][0];
    gp_Mat m;
    m.SetCols(f.x.XYZ(),f.y.XYZ(),f.z.XYZ());
    double x,y,z;
    gp_Quaternion(m).GetEulerAngles(gp_Extrinsic_XYZ,x,y,z);
    constexpr double deg=180/std::numbers::pi;
    auto& p=f.placement;
    p.x=f.o.X();p.y=f.o.Y();p.z=f.o.Z();
    p.absolute_rotation_x=p.rotation_offset_x=p.rotation_x=x*deg;
    p.absolute_rotation_y=p.rotation_offset_y=p.rotation_y=y*deg;
    p.absolute_rotation_z=p.rotation_offset_z=p.rotation_z=z*deg;
    return f;
}

std::vector<std::string> rectangle(Sketch& sketch,const Frame& frame) {
    auto lines=sketch.add_rectangle(0,0,frame.width,frame.height);
    (void)sketch.add_point_reference_constraint(sketch.segments[0].first_point_id,"sketch_origin");
    sketch.dimensions.push_back(sketch.create_segment_dimension(lines[0],DimensionKind::DistanceX));
    sketch.dimensions.push_back(sketch.create_segment_dimension(lines[1],DimensionKind::DistanceY));
    return lines;
}

void bore(Sketch& sketch,const gp_Vec& pos,double radius) {
    const auto circle=sketch.add_circle(pos.X(),pos.Y(),radius,false,0.);
    auto center=sketch.circles.back().center_point_id;
    sketch.dimensions.push_back(sketch.create_axis_dimension(center,"sketch_axis:y"));
    sketch.dimensions.push_back(sketch.create_axis_dimension(center,"sketch_axis:x"));
    sketch.dimensions.push_back(sketch.create_circle_diameter_dimension(circle));
}

// A single protrusion may own the complete profile, including holes and
// corner rounds. Recover the circles from individual cap loops, so equal
// radii or nearby cylinder axes never merge separate holes.
Frame plateProfile(Sketch& sketch,const std::vector<const Surface*>& faces,
        const Part& part,const Feature& feature,double scale) {
    constexpr double pi=std::numbers::pi;
    std::vector<const Surface*> planes;
    const Surface* cap=nullptr;
    for(const auto* s:faces) {
        if(s->kind=="plane") {
            planes.push_back(s);
            if(s->loops.size()>1 && (!cap || s->id<cap->id)) cap=s;
        } else require(s->kind=="cylinder");
    }
    require(cap && cap->loops.size()<=65 && planes.size()==6);
    std::iter_swap(planes.begin(),std::find(planes.begin(),planes.end(),cap));
    const auto frame=boxFrame(planes);
    for(const auto* s:faces) if(s->kind=="cylinder")
        require(vec(s->z).Crossed(frame.z).Magnitude()<1e-9);
    std::map<int,const Edge*> edges;
    for(const auto& e:part.edges)
        if(e.surfaces[0]==cap->id || e.surfaces[1]==cap->id) edges.emplace(e.id,&e);
    std::vector<const Edge*> holes;
    std::array<double,4> corners{};
    bool outer=false;
    for(const auto& loop:cap->loops) {
        auto lines=std::ranges::count_if(loop,[&](int id){return edges.at(id)->kind=="line";});
        if(lines) {
            require(!outer && lines==4 && loop.size()<=8);
            outer=true;
            for(int id:loop) {
                const auto& e=*edges.at(id);
                if(e.kind=="line") continue;
                require(std::abs(e.end-e.start-pi/2)<1e-9);
                auto p=frame.local(e.origin);
                auto high=[&](double v,double extent){
                    bool lo=std::abs(v-e.radius)<tol,hi=std::abs(extent-v-e.radius)<tol;
                    require(lo!=hi);
                    return hi;
                };
                bool right=high(p.X(),frame.width),top=high(p.Y(),frame.height);
                auto& radius=corners[top?(right?2:3):(right?1:0)];
                require(radius==0.);
                radius=e.radius;
            }
        } else {
            const auto& first=*edges.at(loop.front());
            double angle=0;
            for(int id:loop) {
                const auto& e=*edges.at(id);
                require(std::abs(e.radius-first.radius)<tol &&
                    (vec(e.origin)-vec(first.origin)).Magnitude()<tol);
                angle+=e.end-e.start;
            }
            require(std::abs(angle-2*pi)<1e-9);
            holes.push_back(&first);
        }
    }
    require(outer && !holes.empty());
    // Wildfire may only retain the depth and a diameter. Match every
    // reported driver to this profile. Other dimensions are inferred from
    // exact geometry, with no guessed equality or pattern dependencies.
    bool depth=false;
    for(int i:feature.dimensionIndices) {
        const double value=part.dimensions.at(i).value*scale;
        auto matches=[&](double v){return std::abs(value-v)<tol;};
        if(!depth && matches(frame.depth)) depth=true;
        else require(matches(frame.width) || matches(frame.height) ||
            std::ranges::any_of(corners,[&](double r){return r>0 && matches(r);}) ||
            std::ranges::any_of(holes,[&](const Edge* e){return matches(2*e->radius);}));
    }
    require(depth);
    const auto lines=rectangle(sketch,frame);
    for(size_t i=0;i<corners.size();++i) if(corners[i]>0) {
        auto arc=sketch.add_corner_fillet(lines[(i+3)%4],lines[i],corners[i],tol);
        sketch.dimensions.push_back(sketch.create_arc_radius_dimension(arc.arc_id));
    }
    for(const auto* hole:holes)
        bore(sketch,frame.local(hole->origin),hole->radius);
    return frame;
}
}

void reconstructNeutral(Candidate& next,const proe_neutral::Part& part,double scale) {
    std::optional<Frame> frame;
    require(part.features.size()<=64);
    std::map<int,const Surface*> surfaces;
    for(const auto& s:part.surfaces) require(surfaces.emplace(s.id,&s).second);
    for(const auto& feature:part.features) {
        require(!feature.suppressed);
        if(feature.label=="Datum" || feature.label=="Coordinate System") continue;
        const auto label=feature.label+" "+std::to_string(feature.id);
        std::vector<const Surface*> faces;
        for(int id:feature.surfaceIds) {
            faces.push_back(surfaces.at(id));
            surfaces.erase(id);
        }
        // NEU dimensions are evidence for the reconstructed profile, never a
        // substitute for matching the saved boundary and feature ownership.
        const auto dimensions=[&](std::vector<double> expected) {
            std::vector<double> values;
            for(int i:feature.dimensionIndices) values.push_back(part.dimensions.at(i).value*scale);
            std::sort(values.begin(),values.end());
            std::sort(expected.begin(),expected.end());
            require(values.size()==expected.size());
            for(size_t i=0;i<values.size();++i)require(std::abs(values[i]-expected[i])<tol);
        };
        auto sketch=Sketch::create_default();
        sketch.name=label;
        if(!frame) {
            require(feature.label=="Protrusion");
            if(faces.size()>6 && faces.size()==part.surfaces.size()) {
                frame=plateProfile(sketch,faces,part,feature,scale);
            } else {
                frame=boxFrame(faces);
                dimensions({frame->width,frame->height,frame->depth});
                rectangle(sketch,*frame);
            }
        } else {
            require(!faces.empty());
            auto pos=frame->local(faces.front()->origin);
            auto radius=faces.front()->radius;
            for(auto* s:faces) {
                auto p=frame->local(s->origin);
                require(s->kind=="cylinder" && vec(s->z).Crossed(frame->z).Magnitude()<tol &&
                    std::abs(s->radius-radius)<tol && std::hypot(p.X()-pos.X(),p.Y()-pos.Y())<tol);
            }
            if(feature.label=="Round") {
                dimensions({radius});
                auto side=[&](double v,double extent){
                    const bool low=std::abs(v-radius)<tol, high=std::abs(extent-v-radius)<tol;
                    require(low!=high);
                    return low?0.:extent;
                };
                auto edge=corner(next.calculate(),*frame,side(pos.X(),frame->width),side(pos.Y(),frame->height));
                auto fillet=PartDocument::create_fillet_container({edge});
                fillet.name=label;
                fillet.edge_treatment.primary_size=radius;
                next.append(std::move(fillet));
                continue;
            }
            require(feature.label=="Cut");
            dimensions({2*radius,pos.X(),pos.Y()});
            bore(sketch,pos,radius);
        }
        auto c=PartDocument::create_extrusion_container(sketch.id);
        c.name=label;
        c.placement=frame->placement;
        c.extrusion.length_forward=c.extrusion.height=frame->depth;
        if(feature.label=="Cut") {
            c.combine_mode=CombineMode::Subtract;
            c.extrusion.end_condition_forward=EndCondition::ThroughAll;
            c.extrusion.extent=ExtrusionExtent::ThroughAll;
        }
        next.report.relations+=sketch.constraints.size()+sketch.dimensions.size();
        next.append(std::move(c),std::move(sketch));
    }
    require(surfaces.empty());
    next.report.inferred=true;
}
}
