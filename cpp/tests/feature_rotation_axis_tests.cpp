#include <zima/document/part_document.hpp>
#include <zima/document/feature_rotation_axis.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/document/feature_rotation_span.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <numbers>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-7){if(!std::isfinite(a)||std::abs(a-b)>tolerance)throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
void near(kernel::Vec3 a,kernel::Vec3 b){near(a.x,b.x);near(a.y,b.y);near(a.z,b.z);}
template<class F> void rejected(F action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid reference was accepted");}
kernel::ViewerReferenceGeometry source(bool circle,bool reverse) {
    kernel::ViewerReferenceGeometry geometry;
    if(circle) {
        kernel::ViewerEdge edge;edge.reference={"source","arc",""};
        edge.exact_spline=sketcher::circular_curve_geometry({0,0,0},40,.2,2.4);
        if(reverse)std::ranges::reverse(edge.exact_spline->poles);
        geometry.edges.push_back(std::move(edge));
    }else {
        kernel::ViewerAxis axis;axis.point={0,0,0};axis.direction={0,0,reverse?-1.:1.};axis.reference={"source","axis",""};geometry.axes.push_back(axis);
    }
    return geometry;
}
document::PartDocument fixture(bool circle,bool reverse,sketcher::SketchPlane plane,double rotation) {
    auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
    sketch.plane=plane;sketch.plane_auto=false;static_cast<void>(sketch.add_rectangle(10,0,12,3));
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
    feature.feature.sides[0].angle_degrees=90;feature.feature.sides[1].operation=document::FeatureSideOperation::None;
    feature.feature.sides[0].rotation_axis=document::FeatureRotationAxis{{"","source",circle?"arc":"axis"}};
    feature.placement.z=7;feature.placement.rotation_z=rotation;sketch.owner_container_id=feature.id;
    part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;
    static_cast<void>(graph.create_body("Referenced rotation"));graph.insert({document::PartHistoryKind::Feature,feature.id});
    part.set_body_history(graph);part.resolve_constructions(source(circle,reverse));return part;
}
const kernel::RevolutionRequest& request(const std::vector<kernel::HistoryOperation>& operations) {
    for(const auto& op:operations)if(const auto* group=std::get_if<kernel::FeatureGroupRequest>(&op.primitive))
        for(const auto& child:group->children)if(const auto* revolution=std::get_if<kernel::RevolutionRequest>(&child))return *revolution;
    throw std::runtime_error("Referenced rotation produced no request");
}
void definitions() {
    for(bool circle:{false,true})for(bool reverse:{false,true})for(auto plane:{sketcher::SketchPlane::XZ,sketcher::SketchPlane::YZ})for(double angle:{0.,37.,90.}) {
        auto part=fixture(circle,reverse,plane,angle);const auto& feature=part.history.front();
        check(feature.feature.axis_segment_id.empty(),"Reference manufactured a Sketch axis");
        const auto axis=feature.feature.sides[0].rotation_axis;check(axis&&axis->available,"Native source was not resolved");
        near(axis->point,{0,0,-7});near(axis->direction.z,reverse?-1.:1.);
        const auto operations=part.kernel_operations();const auto& revolution=request(operations);
        near(revolution.axis_point,{0,0,0});near(revolution.axis_direction.z,reverse?-1.:1.);
        check(!part.feature_preview_edges(feature,{}).empty(),"Reference has no authored preview");
        const auto serialized=part.serialized();auto reopened=document::PartDocument::from_serialized(serialized);
        check(reopened.history.front().feature==feature.feature,"Native round-trip changed the referenced axis");
        reopened.resolve_constructions(source(circle,reverse));near(request(reopened.kernel_operations()).axis_point,revolution.axis_point);
        reopened.resolve_constructions({});const auto& lost=*reopened.history.front().feature.sides[0].rotation_axis;
        check(!lost.available,"Missing axis still claims valid geometry");near(lost.point,axis->point);near(lost.direction,axis->direction);
        rejected([&]{static_cast<void>(reopened.kernel_operations());});
        auto retained=document::PartDocument::from_serialized(reopened.serialized());
        near(retained.history.front().feature.sides[0].rotation_axis->point,axis->point);
        retained.resolve_constructions(source(circle,reverse));check(retained.history.front().feature.sides[0].rotation_axis->available,"Replacement source did not repair the axis");
    }
}
void material() {
    kernel::OcctKernel engine;
    for(bool circle:{false,true})for(bool reverse:{false,true})for(double rotation:{0.,37.}) {
        auto part=fixture(circle,reverse,sketcher::SketchPlane::XZ,rotation);
        const auto result=engine.evaluate_history(part.kernel_operations());check(!result.empty(),"Rotation produced no material");
        near(result.back().volume,(144.-100.)*3*std::numbers::pi/4,1e-5);
    }
}
void independent_sides() {
    auto part=fixture(false,false,sketcher::SketchPlane::XZ,0);auto p=part.history.front().feature;
    p.sides[0].angle_degrees=300;p.sides[1]=p.sides[0];p.sides[1].rotation_axis->point.x=20;
    document::validate_feature_parameters(p);const auto before=p;document::normalize_feature_rotations(p,0);
    check(p==before,"Different axes clamped each other's angles");
    check(document::load_feature_parameters(document::serialize_feature_parameters(p))==p,"Independent axes did not persist");
    p.sides[1].rotation_axis=p.sides[0].rotation_axis;rejected([&]{document::validate_feature_parameters(p);});
    p.sides[1].operation=document::FeatureSideOperation::None;p.sides[0].rotation_axis->direction={0,0,0};
    rejected([&]{document::serialize_feature_parameters(p);});
}
void support_identity() {
    for(int kind:{0,1,2})for(bool flip:{false,true})for(const auto* path:{"first","second"}) {
        kernel::ViewerReferenceGeometry geometry;
        for(const auto* occurrence:{"first","second"}) {
            const kernel::Vec3 point{occurrence==std::string_view(path)?1.:1001.,2,3};
            kernel::FaceReference reference{"support","axis-source",occurrence};
            if(kind==0) {
                kernel::ViewerAxis axis;axis.reference={"support","axis-source",occurrence};axis.point=point;axis.direction={2,4,6};geometry.axes.push_back(axis);
            }else if(kind==1) {
                kernel::ViewerEdge edge;edge.reference={"support","axis-source",occurrence};kernel::BSplineGeometry line;
                line.degree=1;line.knots={0,0,1,1};line.weights={1,1};line.poles={point,kernel::dimension_add(point,{1,2,3})};
                edge.exact_spline=line;geometry.edges.push_back(edge);
            }else {
                kernel::SurfaceGeometry surface;surface.kind=kernel::SurfaceGeometry::Kind::Cylinder;
                surface.origin=point;surface.axis={2,4,6};surface.radius=17;reference.surface=std::make_shared<const kernel::SurfaceGeometry>(surface);
                geometry.triangle_references.push_back(reference);
            }
        }
        document::ConstructionReference selected{path,"support","axis-source"};selected.flip=flip;
        const auto axis=document::feature_rotation_axis_source(selected,geometry,1e-8);
        check(axis.has_value(),"Exact native line/cylinder/axis was rejected");near(axis->point,{1,2,3});
        near(axis->direction,kernel::dimension_scale(kernel::dimension_unit({1,2,3}),flip?-1.:1.));
        check(axis->reference.instance_path==path,"Coincident source axis lost its occurrence identity");
        selected.instance_path="missing";check(!document::feature_rotation_axis_source(selected,geometry,1e-8),"Axis fell back to another occurrence");
    }
    kernel::ViewerReferenceGeometry geometry;kernel::ViewerEdge edge;edge.reference={"support","wire",""};edge.points={{1,2,3},{4,5,6}};
    geometry.edges.push_back(edge);check(!document::feature_rotation_axis_source({"","support","wire"},geometry,1e-8),"Display-only wire became a mathematical axis");
}
}
int main(){try{definitions();material();independent_sides();support_identity();std::cout<<"24 axis/frame cases, 8 exact-volume rotations, 12 line/cylinder/axis occurrence cases, persistence/loss/repair and independent sides passed\n";return 0;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
