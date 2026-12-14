#include "history_recovery.hpp"
#include "../proe_neutral/reader.hpp"
#include <BRepAdaptor_Curve.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <TopoDS.hxx>
#include <gp_Quaternion.hxx>
#include <algorithm>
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
            frame=boxFrame(faces);
            dimensions({frame->width,frame->height,frame->depth});
            auto lines=sketch.add_rectangle(0,0,frame->width,frame->height);
            (void)sketch.add_point_reference_constraint(sketch.segments[0].first_point_id,"sketch_origin");
            sketch.dimensions.push_back(sketch.create_segment_dimension(lines[0],DimensionKind::DistanceX));
            sketch.dimensions.push_back(sketch.create_segment_dimension(lines[1],DimensionKind::DistanceY));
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
            const auto circle=sketch.add_circle(pos.X(),pos.Y(),radius);
            auto center=sketch.circles.front().center_point_id;
            sketch.dimensions.push_back(sketch.create_axis_dimension(center,"sketch_axis:y"));
            sketch.dimensions.push_back(sketch.create_axis_dimension(center,"sketch_axis:x"));
            sketch.dimensions.push_back(sketch.create_circle_diameter_dimension(circle));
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
