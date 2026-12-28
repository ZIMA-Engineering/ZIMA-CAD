#include "history_recovery.hpp"
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Quaternion.hxx>
#include <gp_Lin.hxx>
#include <algorithm>
#include <numbers>
#include <sstream>

namespace zima::interchange::recovery {
namespace {
constexpr double linear=1e-7; // mm
constexpr double angular=1e-10; // radians

// Accept only a lone solid, never a compound with additional sheet or wire data.
TopoDS_Shape single_solid(const kernel::FrozenStepComponent& component) {
    require(component.brep && component.appearance.groups.empty());
    BRepTools_ShapeSet archive(false);
    std::istringstream input(*component.brep);
    input.imbue(std::locale::classic());
    archive.Read(input);
    TopoDS_Shape shape;
    archive.Read(shape,input);
    require(input && !shape.IsNull());
    while(shape.ShapeType()==TopAbs_COMPOUND) {
        TopoDS_Iterator child(shape);
        require(child.More());
        shape=child.Value();
        child.Next();
        require(!child.More());
    }
    require(shape.ShapeType()==TopAbs_SOLID && BRepCheck_Analyzer(shape).IsValid());
    return shape;
}

struct Limits {
    gp_Dir normal;
    double lo{},hi{};
    bool paired{};
};

// Opposed analytic planes determine the base frame. A cylindrical wall fixes
// the extrusion direction. For a plain block prefer the most Z-aligned pair.
void reconstruct(Candidate& next,const TopoDS_Shape& solid) {
    std::vector<Limits> axes;
    std::vector<gp_Cylinder> walls;
    for(TopExp_Explorer it(solid,TopAbs_FACE);it.More();it.Next()) {
        BRepAdaptor_Surface surface(TopoDS::Face(it.Current()));
        if(surface.GetType()==GeomAbs_Cylinder) {
            require(walls.size()<64);
            walls.push_back(surface.Cylinder());
            continue;
        }
        require(surface.GetType()==GeomAbs_Plane);
        const auto plane=surface.Plane();
        auto n=plane.Axis().Direction();
        auto pair=std::ranges::find_if(axes,[&](const Limits& a){return a.normal.IsParallel(n,angular);});
        if(pair==axes.end()) {
            require(axes.size()<3);
            for(const auto& a:axes)require(a.normal.IsNormal(n,angular));
            auto c=n.XYZ();
            auto major=std::abs(c.X())>=std::abs(c.Y())?c.X():c.Y();
            if(std::abs(c.Z())>std::abs(major))major=c.Z();
            if(major<0)n.Reverse();
            axes.push_back({n,n.XYZ().Dot(plane.Location().XYZ())});
        } else {
            require(!pair->paired);
            pair->hi=pair->normal.XYZ().Dot(plane.Location().XYZ());
            if(pair->hi<pair->lo)std::swap(pair->hi,pair->lo);
            require(pair->hi-pair->lo>linear);
            pair->paired=true;
        }
    }
    require(axes.size()==3 || (axes.size()==1 && !walls.empty() && walls.size()<=2));
    for(const auto& a:axes)require(a.paired);
    const auto cap=*std::ranges::max_element(axes,{},[&](const Limits& a){
        return std::abs(walls.empty()?a.normal.Z():a.normal.Dot(walls.front().Axis().Direction()));
    });
    const auto z=cap.normal;
    for(const auto& wall:walls)require(z.IsParallel(wall.Axis().Direction(),angular));
    auto sketch=Sketch::create_default();
    gp_Dir x=gp_Ax2(gp_Pnt(),z).XDirection();
    gp_XYZ origin=z.XYZ()*cap.lo;
    if(axes.size()==3) {
        std::erase_if(axes,[&](const Limits& a){return a.normal.IsParallel(z,angular);});
        if(std::abs(axes[1].normal.X())>std::abs(axes[0].normal.X()))std::swap(axes[0],axes[1]);
        const auto& u=axes[0];
        const auto& v=axes[1];
        x=u.normal;
        const auto y=z.Crossed(x);
        origin+=x.XYZ()*u.lo+v.normal.XYZ()*(y.Dot(v.normal)>0?v.lo:v.hi);
        const auto lines=sketch.add_rectangle(0,0,u.hi-u.lo,v.hi-v.lo);
        (void)sketch.add_point_reference_constraint(sketch.segments[0].first_point_id,"sketch_origin");
        sketch.dimensions.push_back(sketch.create_segment_dimension(lines[0],DimensionKind::DistanceX));
        sketch.dimensions.push_back(sketch.create_segment_dimension(lines[1],DimensionKind::DistanceY));
        for(const auto& wall:walls) {
            const auto offset=wall.Location().XYZ()-origin;
            const auto circle=sketch.add_circle(offset.Dot(x.XYZ()),offset.Dot(y.XYZ()),wall.Radius(),false,0.);
            const auto center=sketch.circles.back().center_point_id;
            sketch.dimensions.push_back(sketch.create_axis_dimension(center,"sketch_axis:y"));
            sketch.dimensions.push_back(sketch.create_axis_dimension(center,"sketch_axis:x"));
            sketch.dimensions.push_back(sketch.create_circle_diameter_dimension(circle));
        }
    } else {
        const auto center=walls.front().Location().XYZ();
        origin+=center-z.XYZ()*center.Dot(z.XYZ());
        for(const auto& wall:walls) {
            require(gp_Lin(wall.Axis()).Distance(gp_Pnt(origin))<=linear);
            auto circle=sketch.add_circle(0,0,wall.Radius(),false,0.);
            if(sketch.circles.size()==1)
                (void)sketch.add_point_reference_constraint(sketch.circles.front().center_point_id,"sketch_origin");
            sketch.dimensions.push_back(sketch.create_circle_diameter_dimension(circle));
        }
    }
    auto feature=PartDocument::create_feature_container(sketch.id);
    feature.feature.sides[0].length=cap.hi-cap.lo;
    gp_Mat m;
    m.SetCols(x.XYZ(),z.Crossed(x).XYZ(),z.XYZ());
    double rx,ry,rz;
    gp_Quaternion(m).GetEulerAngles(gp_Extrinsic_XYZ,rx,ry,rz);
    constexpr double deg=180/std::numbers::pi;
    auto& p=feature.placement;
    p.x=origin.X();p.y=origin.Y();p.z=origin.Z();
    p.absolute_rotation_x=p.rotation_offset_x=p.rotation_x=rx*deg;
    p.absolute_rotation_y=p.rotation_offset_y=p.rotation_y=ry*deg;
    p.absolute_rotation_z=p.rotation_offset_z=p.rotation_z=rz*deg;
    next.report.inferred=true;
    next.report.relations=sketch.constraints.size()+sketch.dimensions.size();
    next.append(std::move(feature),std::move(sketch));
}
}

std::optional<StepImportedPart> infer_prism(const PartDocument& doc,
        const std::vector<kernel::BodyResult>& previous,const std::filesystem::path& source,
        const kernel::FrozenStepComponent& component,std::stop_token stop,HistoryRecovery& report) {
    return attempt(stop,[&] {
        kernel::check_step_cancelled(stop);
        const auto saved=single_solid(component);
        Candidate next(doc,source,stop);
        reconstruct(next,saved);
        auto result=next.finish(doc,previous,saved,report);
        if(!component.appearance.body.color.empty())
            result.document.appearance.bodies[result.document.body_history.bodies().front().scope.id]=component.appearance.body;
        return result;
    });
}
}
