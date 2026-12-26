#include <zima/workspace/stock_measurements.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Pln.hxx>
#include <zima/kernel/feature_rotation_direction.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::workspace {
namespace {
constexpr double pi=std::numbers::pi;
constexpr double tolerance=1.e-7;

Bnd_Box bounds(const TopoDS_Shape& shape) {
    Bnd_Box box;
    BRepBndLib::AddOptimal(shape,box,false,false);
    return box;
}

Bnd_Box along(const TopoDS_Shape& shape,const gp_Pnt& origin,const gp_Dir& direction) {
    gp_Trsf transform;
    transform.SetTransformation(gp_Ax3(origin,direction));
    return bounds(shape.Moved(TopLoc_Location(transform)));
}

// The supporting plane at the last polar angle contains the bend axis.
// In a sector no wider than pi the support changes sign exactly once.
// Zero is tested on the finished solid, including holes and all end cuts.
std::optional<double> angular_limit(TopoDS_Shape shape,const gp_Pnt& origin,
        const gp_Dir& radial,const gp_Dir& tangent,double radius,double half_span) {
    double low=-half_span,high=half_span;
    if(half_span>pi/2.) {
        const auto face=BRepBuilderAPI_MakeFace(gp_Pln(origin,tangent)).Face();
        const auto half=BRepPrimAPI_MakeHalfSpace(face,origin.Translated(gp_Vec(tangent))).Solid();
        BRepAlgoAPI_Common clip;
        clip.SetNonDestructive(true);
        clip.SetArguments({shape});clip.SetTools({half});clip.Build();
        if(!clip.IsDone())return {};
        shape=clip.Shape();
        low=0.;
    }
    const auto support=[&](double angle) {
        const auto normal=gp_Vec(tangent)*std::cos(angle)-gp_Vec(radial)*std::sin(angle);
        const auto box=along(shape,origin,gp_Dir(normal));
        return box.IsVoid()||box.IsOpen()?-INFINITY:box.CornerMax().Z();
    };
    double left=support(low),right=support(high);
    if(!std::isfinite(left)||!std::isfinite(right)||left < -tolerance||right>2.*tolerance)return {};
    if(std::abs(right)<=2.*tolerance)return high;
    for(int i=0;i<64&&(high-low)*radius>tolerance;++i) {
        // Start near the authored cap, then take bracketed secant steps.
        double next=i==0?high+right/radius:high+right*(high-low)/(left-right);
        if(!(next>low&&next<high)||i%4==3)next=(low+high)*.5;
        const double value=support(next);
        if(!std::isfinite(value))return {};
        if(std::abs(value)<tolerance*.25)return next;
        if(value>0.){low=next;left=value;}else {high=next;right=value;}
    }
    return (low+high)*.5;
}

std::optional<double> developed(const TopoDS_Shape& shape,const sketcher::Sketch& sketch,
        const document::FeatureParameters& feature,bool trimmed) {
    const auto seg=std::ranges::find_if(sketch.segments,[&](const auto& s){return s.id==feature.axis_segment_id;});
    if(seg==sketch.segments.end())return {};
    const auto a=sketch.find_point(seg->first_point_id),b=sketch.find_point(seg->second_point_id);
    if(!a||!b)return {};
    const auto world=[&](double x,double y){
        const auto p=sketch.world_point(x,y);
        return gp_Pnt(p.x,p.y,p.z);
    };
    // Catalogue sections use the centre of their rectangular envelope,
    // including asymmetric angles, channels and tees.
    Bnd_Box section;
    for(const auto& s:sketch.segments)if(!s.construction&&!s.centerline&&s.id!=seg->id) {
        for(const auto* id:{&s.first_point_id,&s.second_point_id}) {
            const auto p=sketch.find_point(*id);
            if(!p)return {};
            section.Add(gp_Pnt(p->x,p->y,0.));
        }
    }
    for(const auto& c:sketch.circles)if(!c.construction&&!c.centerline) {
        const auto p=sketch.find_point(c.center_point_id);
        if(!p)return {};
        section.Add(gp_Pnt(p->x-c.radius,p->y-c.radius,0.));
        section.Add(gp_Pnt(p->x+c.radius,p->y+c.radius,0.));
    }
    if(section.IsVoid()||std::ranges::any_of(sketch.arcs,[](const auto& c){return !c.construction&&!c.centerline;}))return {};
    const auto center=world(.5*(section.CornerMin().X()+section.CornerMax().X()),
                            .5*(section.CornerMin().Y()+section.CornerMax().Y()));
    const auto start=world(a->x,a->y);
    const gp_Dir axis(gp_Vec(start,world(b->x,b->y)));
    const auto origin=start.Translated(gp_Vec(axis)*gp_Vec(start,center).Dot(gp_Vec(axis)));
    const double radius=origin.Distance(center);
    if(radius<tolerance)return {};
    double span=0.,middle=0.;
    for(int i:{0,1}) {
        const auto side=feature.effective_side(i);
        if(side.operation==document::FeatureSideOperation::None)continue;
        if(side.rotation_axis||side.rotation_extent==document::FeatureRotationExtent::UpTo)return {};
        const double angle=side.rotation_extent==document::FeatureRotationExtent::Full?2.*pi:side.angle_degrees*pi/180.;
        span+=angle;
        middle+=.5*angle*feature.side_direction_sign(i);
    }
    if(!(span>0.&&span<=2.*pi+1.e-10))return {};
    if(!trimmed)return radius*span;
    gp_Dir radial(gp_Vec(origin,center));
    if(kernel::feature_rotation_reversed({axis.X(),axis.Y(),axis.Z()},
           {radial.X(),radial.Y(),radial.Z()},sketch.resolved_normal))middle=-middle;
    radial.Rotate(gp_Ax1(origin,axis),middle);
    const auto tangent=axis.Crossed(radial);
    const auto lo=angular_limit(shape,origin,radial,tangent.Reversed(),radius,.5*span);
    const auto hi=angular_limit(shape,origin,radial,tangent,radius,.5*span);
    if(!lo||!hi||*lo+*hi<=0.)return {};
    return radius*(*lo+*hi);
}

std::optional<double> stock_length(const document::PartDocument& doc,const kernel::BodyResult& result,
        const TopoDS_Shape& placed) {
    using namespace document;
    if(result.body_outputs.size()>1||result.body_boundaries.size()>1)return {};
    const FeatureParameters* base=nullptr;
    bool trimmed=false;
    for(const auto& item:doc.history) {
        if(item.suppressed||item.feature_kind==FeatureKind::Sketch)continue;
        if(item.feature_kind==FeatureKind::Feature&&item.feature.type!=FeatureType::Modeling)continue;
        if(base) {trimmed=true;continue;}
        if(item.feature_kind!=FeatureKind::Feature||item.combine_mode!=CombineMode::Add)return {};
        base=&item.feature;
    }
    if(!base)return {};
    const auto sketch=std::ranges::find_if(doc.sketches,[&](const auto& s){return s.id==base->sketch_id;});
    if(sketch==doc.sketches.end())return {};
    auto operation=FeatureSideOperation::None;
    for(int i:{0,1}) {
        const auto side=base->effective_side(i).operation;
        if(side==FeatureSideOperation::None)continue;
        if(operation!=FeatureSideOperation::None&&operation!=side)return {};
        operation=side;
    }
    // Sketch coordinates refer to the branch before its Body placement.
    auto shape=placed;
    if(!result.body_boundaries.empty()){
        const auto& local=result.body_boundaries.begin()->second;
        if(local.empty()||local.back().kernel_shape.empty())return {};
        shape=kernel::read_calculated_body_shape(local.back());
    }
    if(shape.IsNull())return {};
    if(operation==FeatureSideOperation::Revolution)return developed(shape,*sketch,*base,trimmed);
    if(operation!=FeatureSideOperation::Extrusion)return {};
    const auto n=sketch->resolved_normal;
    const auto box=along(shape,gp_Pnt(),gp_Dir(n.x,n.y,n.z));
    if(box.IsVoid()||box.IsOpen())return {};
    return box.CornerMax().Z()-box.CornerMin().Z();
}
}

std::map<std::string,double> part_relation_values(const document::PartDocument& doc,
        const std::vector<kernel::BodyResult>& frames) {
    auto values=document::physical_values(doc,frames);
    const bool box=doc.relations.find("model.box_")!=std::string::npos;
    const bool length=doc.relations.find("model.stock_length")!=std::string::npos;
    if((!box&&!length)||frames.empty())return values;
    const auto& final=frames.back();
    if(!final.has_solid()||!final.calculation_errors.empty()||final.kernel_shape.empty())return values;
    const auto unit=document::length_unit_mm(doc.document_units.at("Length"));
    try {
        TopoDS_Shape placed;
        if(box||final.body_boundaries.empty())placed=kernel::read_calculated_body_shape(final);
        if(box){
            const auto extents=bounds(placed);
            if(!extents.IsVoid()&&!extents.IsOpen()) {
                const gp_Vec dimensions(extents.CornerMin(),extents.CornerMax());
                values["model.box_x"]=dimensions.X()/unit;
                values["model.box_y"]=dimensions.Y()/unit;
                values["model.box_z"]=dimensions.Z()/unit;
            }
        }
        if(length)if(const auto mm=stock_length(doc,final,placed);mm&&std::isfinite(*mm)&&*mm>0.)
            values["model.stock_length"]=*mm/unit;
    } catch(const Standard_Failure&) {
        // Leave unavailable calculated inputs empty, as with missing mass.
    }
    return values;
}
} // namespace zima::workspace
