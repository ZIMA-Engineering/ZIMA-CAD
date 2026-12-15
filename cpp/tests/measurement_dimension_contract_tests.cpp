#include "profile_solid_fixture.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <zima/document/dimension_layout_json.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/model_annotations.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/part_document.hpp>
using namespace zima;
using namespace zima::drawing;
namespace {
void require(bool b, const char *message) {
    if (!b)
        throw std::runtime_error(message);
}
std::vector<MeasurementCandidate> checked_candidates(const DrawingView& view,Point2 point,double tolerance,
                                                       const MeasurementPickRequest& request) {
    static MeasurementPicker picker;
    const auto expected=measurement_candidates(view,point,tolerance,request);
    auto actual=picker.candidates(view,point,tolerance,request);
    require(actual.size()==expected.size(),"Prepared picker changed measurement candidates");
    for(std::size_t i=0;i<actual.size();++i)
        require(actual[i].attachment==expected[i].attachment&&actual[i].position==expected[i].position&&
                actual[i].distance==expected[i].distance&&actual[i].point_target==expected[i].point_target,
                "Prepared picker changed ordered measurement contacts");
    return actual;
}
void near(double a, double b) {
    if (std::abs(a - b) > 1e-6)
        throw std::runtime_error("Measurement mismatch: " + std::to_string(a) + " / " + std::to_string(b));
}
kernel::EdgeReference ref(std::string name) { return {"profile", std::move(name), {}}; }
kernel::ViewerEdge line(std::string name, kernel::Vec3 a, kernel::Vec3 b) { return {{a, b}, ref(name)}; }
kernel::ViewerEdge circle(std::string name, double x, double y, double radius,
                          double angle = 2 * std::numbers::pi) {
    kernel::ViewerEdge edge;
    edge.reference = ref(name);
    for (int i = 0; i <= 96; ++i) {
        const double t = angle * i / 96;
        edge.points.push_back({x + radius * std::cos(t), y + radius * std::sin(t), 0});
    }
    return edge;
}
DrawingView view(kernel::ViewerMesh mesh) {
    auto v = DrawingDocument::create_view("source", "source.prtz", mesh, ViewOrientation::Top);
    v.camera = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    v.projected_edges = project_edges(mesh, v.camera);
    return v;
}
} // namespace
#include "drawing_axis_cross_contract.inc"
int main() {
    try {
        verify_drawing_axis_cross_contract();
        verify_exact_circular_contacts();
        {
            // The same edge occurs twice. Hiding the selected instance must
            // neither invalidate its dimension nor retarget the visible copy.
            auto wall=line("wall",{0,0,0},{20,0,0});wall.reference.instance_path="sub/A";
            auto other=wall;other.reference.instance_path="sub/B";
            kernel::ViewerMesh mesh;mesh.edges={wall};mesh.original_references.edges={wall,other};
            auto v=view(mesh);
            auto d=make_drawing_dimension(v.id);
            d.direction=DimensionDirection::Horizontal;
            d.attachments={{DimensionAttachmentKind::CurvePoint,wall.reference,{},0},
                           {DimensionAttachmentKind::CurvePoint,wall.reference,{},1}};
            refresh_drawing_dimension(v,d);
            near(evaluate_drawing_dimension(v,d).presentations.at(0).value,20);
            const auto contacts=d.attachments;
            d=deserialize_drawing_dimensions(serialize_drawing_dimensions({d})).front();
            mesh.edges={other};
            wall.points={{0,0,0},{35,0,0}};
            mesh.original_references.edges={other,wall};
            v.display_style=DisplayStyle::VisibleEdges;
            v.projected_edges=project_edges(mesh,v.camera);
            capture_measurement_geometry(v,mesh);
            require(measurement_reference_geometry(v,wall.reference).empty(),"Hidden instance still had a stroke");
            refresh_drawing_dimension(v,d);
            const auto updated=evaluate_drawing_dimension(v,d);
            require(updated.state==MeasurementState::Resolved&&d.attachments==contacts,"Occlusion lost original reference");
            near(updated.presentations.at(0).value,35);
            v.breaks={{"cut",false,34,2,1}};
            require(evaluate_drawing_dimension(v,d).state==MeasurementState::Hidden,"Break did not hide the witness");
            v.breaks.clear();
            near(evaluate_drawing_dimension(v,d).presentations.at(0).value,35);
            mesh.original_references.edges={other};
            capture_measurement_geometry(v,mesh);
            const auto lost=evaluate_drawing_dimension(v,d);
            require(lost.state==MeasurementState::Unresolved&&d.attachments==contacts,"Lost edge rebound to another instance");
            near(lost.presentations.at(0).value,35);
        }
        for(const int direction:{1,-1})for(const double radius:{2.,6.,3.})
            for(const auto kind:{DrawingDimensionKind::Radius,DrawingDimensionKind::Diameter}) {
                kernel::ViewerMesh mesh;mesh.edges={circle("semicircle",0,0,radius,direction*std::numbers::pi)};
                auto current=view(mesh);MeasurementPickRequest request;request.circles_only=true;
                request.cylinder_diameters=kind==DrawingDimensionKind::Diameter;
                const auto picks=checked_candidates(current,{0,direction*radius},.01,request);
                require(!picks.empty(),"Semicircle cannot be selected for R/diameter");
                auto dimension=make_drawing_dimension(current.id,kind);dimension.attachments[0]=picks.front().attachment;
                for(auto delta:std::array{Point2{1,2},Point2{-2,-1},Point2{1,-1}}) {
                    refresh_drawing_dimension(current,dimension);drag_drawing_dimension(current,dimension,0,0,delta);
                    const auto result=evaluate_drawing_dimension(current,dimension);
                    require(result.state==MeasurementState::Resolved,"Semicircle R/diameter became unresolved");
                    near(result.presentations.front().value,radius*(kind==DrawingDimensionKind::Diameter?2:1));
                }
            }
        {
            kernel::ViewerMesh mesh;mesh.edges={circle("full",0,0,5),circle("arc",20,0,5,std::numbers::pi),line("base",{0,20,0},{20,20,0}),line("parallel",{0,30,0},{20,30,0}),line("angled",{0,40,0},{20,50,0})};
            const auto current=view(mesh);
            MeasurementPickRequest automatic;automatic.automatic_dimension=true;
            for(const auto& [point,kind]:std::vector<std::pair<Point2,DrawingDimensionKind>>{{{0,5},DrawingDimensionKind::Diameter},{{20,5},DrawingDimensionKind::Radius}}) {
                const auto picks=checked_candidates(current,point,.01,automatic);
                require(!picks.empty()&&!picks.front().point_target,"Automatic circular geometry was not offered");
                require(automatic_dimension_kind(current,picks.front().attachment)==kind,"Automatic R/diameter inference failed");
            }
            for(bool reverse:{false,true})for(bool parallel:{false,true}) {
                DimensionAttachment a{DimensionAttachmentKind::Line,ref("base")},b{DimensionAttachmentKind::Line,ref(parallel?"parallel":"angled")};
                if(reverse)std::swap(a,b);
                require(automatic_dimension_kind(current,a,&b)==(parallel?DrawingDimensionKind::Linear:DrawingDimensionKind::Angular),"Automatic line pair inference depends on selection order");
                a.kind=DimensionAttachmentKind::Point;
                require(automatic_dimension_kind(current,a,&b)==DrawingDimensionKind::Linear,"Automatic point/line did not retain a linear dimension");
            }
        }
        std::cout<<"Semicircle R/diameter: 12 orientation/radius/kind cases and repeated label drags passed\n";
        {
            const std::string first="drawing-contour:4:wall:side:1",second="drawing-contour:4:wall:side:-1";
            kernel::ViewerMesh mesh;mesh.edges={line(first,{-5,0,0},{-5,20,0}),line(second,{5,0,0},{5,20,0})};
            auto current=view(mesh);MeasurementPickRequest request;request.circles_only=true;request.cylinder_diameters=true;
            auto picks=checked_candidates(current,{-5,7},.01,request);require(picks.size()==1,"Exact cylinder support missing");
            auto diameter=make_drawing_dimension(current.id,DrawingDimensionKind::Diameter);diameter.attachments[0]=picks.front().attachment;
            near(evaluate_drawing_dimension(current,diameter).presentations.front().value,10);
            require(drawing_dimension_text(diameter,evaluate_drawing_dimension(current,diameter).presentations.front())=="⌀10","Linear diameter presentation lost the diameter symbol");
            MeasurementPickRequest lines;lines.lines_only=true;lines.mode=int(DimensionAttachmentKind::Line);
            for(bool reverse:{false,true}) {
                auto a=checked_candidates(current,{-5,7},.01,lines);
                auto b=checked_candidates(current,{5,13},.01,lines);
                require(!a.empty()&&!b.empty(),"Angular picker rejected a cylinder silhouette");
                auto angular=make_drawing_dimension(current.id,DrawingDimensionKind::Angular);
                angular.attachments={a.front().attachment,b.front().attachment};
                if(reverse)std::swap(angular.attachments[0],angular.attachments[1]);
                const auto before=angular.attachments;
                for(Point2 place:std::array{Point2{8,9},Point2{-8,12},Point2{7,5}}) {
                    place_drawing_dimension(current,angular,0,place);
                    const auto result=evaluate_drawing_dimension(current,angular);
                    require(result.state==MeasurementState::Resolved,"Angular evaluator rejected picked cylinder generators");
                    near(std::remainder(result.presentations.front().value,180),0);
                    require(angular.attachments[0].reference==before[0].reference&&angular.attachments[1].reference==before[1].reference,"Angular placement changed cylinder identities");
                }
                require(deserialize_drawing_dimensions(serialize_drawing_dimensions({angular})).front()==angular,"Cylinder angle roundtrip changed reference identity");
            }
            for(int variant=0;variant<5;++variant) {
                auto invalid=mesh;
                if(variant==0){invalid.edges[0].reference.semantic_key="left";invalid.edges[1].reference.semantic_key="right";}
                if(variant==1){invalid.edges[0].points.back().x=-7;invalid.edges[1].points.back().x=7;}
                if(variant==2)invalid.edges[1].reference.instance_path="different-occurrence";
                if(variant==3)invalid.edges[1].reference.owner_id="different-feature";
                if(variant==4)invalid.edges[1].reference.semantic_key="drawing-contour:4:other:side:-1";
                auto rejected=view(invalid);
                require(checked_candidates(rejected,{-5,7},.01,request).empty(),"Diameter accepted arbitrary lines, a cone or a different face/occurrence");
            }
            current.camera={{0,1,0},{0,0,1},{1,0,0}};
            require(evaluate_drawing_dimension(current,diameter).state!=MeasurementState::Resolved,"Stale camera silently foreshortened a diameter");
        }
        {
            kernel::ViewerMesh mesh;mesh.edges={circle("closed",0,0,5),line("straight",{10,0,0},{30,0,0}),circle("open",40,0,5,std::numbers::pi)};
            const auto v=view(mesh);
            for(const int mode:{-1,int(DimensionAttachmentKind::Point),int(DimensionAttachmentKind::CurvePoint)}) {
                MeasurementPickRequest request;request.mode=mode;
                for(const auto p:std::array{Point2{5/std::sqrt(2.),5/std::sqrt(2.)},Point2{0,5},Point2{5,0}}) {
                    const auto offered=checked_candidates(v,p,.01,request);
                    require(std::ranges::none_of(offered,[](const auto& item){return item.attachment.kind==DimensionAttachmentKind::CurvePoint;}),"Closed circle offered an arbitrary point or parameter seam");
                    if(mode<0)require(!offered.empty()&&offered.front().attachment.kind==DimensionAttachmentKind::Tangent,"Automatic curved support did not offer tangency");
                }
                const auto line_picks=checked_candidates(v,{13,0},.01,request);
                require(std::ranges::none_of(line_picks,[](const auto& p){return p.attachment.kind==DimensionAttachmentKind::CurvePoint;}),"Straight edge offered arbitrary point");
                const auto arc_middle=checked_candidates(v,{40,5},.01,request);
                require(std::ranges::none_of(arc_middle,[](const auto& p){return p.attachment.kind==DimensionAttachmentKind::CurvePoint;}),"Arc parameter midpoint offered as a geometric point");
                require(!checked_candidates(v,{45,0},.01,request).empty(),"Open arc lost its real endpoint");
            }
            for(const int side:{1,-1}) {
                MeasurementPickRequest request;request.mode=int(DimensionAttachmentKind::Tangent);
                const auto offered=checked_candidates(v,{0,5},.01,request);
                require(std::ranges::any_of(offered,[&](const auto& p){return p.attachment.kind==DimensionAttachmentKind::Tangent&&p.attachment.side==side;}),"Explicit tangent side lost");
            }
            MeasurementPickRequest radius;radius.circles_only=true;
            require(!checked_candidates(v,{5/std::sqrt(2.),5/std::sqrt(2.)},.01,radius).empty(),"Radius arrow placement was disabled with arbitrary dimension points");
        }
        {
            kernel::ViewerMesh mesh;
            auto rim=circle("rim",0,0,5);
            for(auto& p:rim.points)std::swap(p.y,p.z);
            mesh.edges={rim,line("bevel",{0,0,0},{5,5,0}),line("parallel",{0,3,0},{10,3,0})};
            auto v=view(mesh);const auto original=v.measurement_geometry;
            MeasurementPickRequest request;request.lines_only=true;request.mode=int(DimensionAttachmentKind::Line);
            auto picks=checked_candidates(v,{2,0},.01,request);
            require(!picks.empty()&&picks.front().attachment.reference==ref("rim"),"Edge-on circle rejected as straight support");
            near(picks.front().position.x,2);near(picks.front().position.y,0);
            for(const bool reverse:{false,true}) {
                auto angle=make_drawing_dimension(v.id,DrawingDimensionKind::Angular);
                angle.attachments={picks.front().attachment,{DimensionAttachmentKind::Line,ref("bevel"),{},.5}};
                if(reverse)std::swap(angle.attachments[0],angle.attachments[1]);
                near(evaluate_drawing_dimension(v,angle).presentations.front().value,45);
                for(const Point2 p:std::array{Point2{7,2},Point2{-7,2},Point2{7,2}}) {
                    place_drawing_dimension(v,angle,0,p);
                    const auto value=evaluate_drawing_dimension(v,angle).presentations.front().value;
                    require(std::abs(value-45)<1e-6||std::abs(value-135)<1e-6,"Projected support lost angular sector");
                    drag_drawing_dimension(v,angle,0,0,{.1,.2});
                    near(evaluate_drawing_dimension(v,angle).presentations.front().value,value);
                }
                require(deserialize_drawing_dimensions(serialize_drawing_dimensions({angle})).front()==angle,"Projected angular reference did not roundtrip");
            }
            auto linear=make_drawing_dimension(v.id,DrawingDimensionKind::Linear);
            linear.attachments={picks.front().attachment,{DimensionAttachmentKind::Line,ref("parallel"),{},.5}};
            near(evaluate_drawing_dimension(v,linear).presentations.front().value,3);
            linear.direction=DimensionDirection::Parallel;linear.parallel_reference=ref("bevel");
            require(evaluate_drawing_dimension(v,linear).state==MeasurementState::Resolved,"Projected rim failed explicit dimension direction");
            linear.parallel_reference=ref("rim");
            require(evaluate_drawing_dimension(v,linear).state==MeasurementState::Resolved,"Projected rim failed parallel reference");
            require(v.measurement_geometry==original&&!v.measurement_geometry->curves.front().line&&v.measurement_geometry->curves.front().circle,"Dimension changed original circular geometry");
            // A slight tilt remains an ellipse and must never become a line.
            v.camera={{1,0,0},{0,std::cos(.01),std::sin(.01)},{0,-std::sin(.01),std::cos(.01)}};
            v.projected_edges=project_edges(mesh,v.camera);
            const auto tilted=checked_candidates(v,{2,0},.1,request);
            require(std::ranges::none_of(tilted,[&](const auto& p){return p.attachment.reference==ref("rim");}),"Oblique ellipse accepted as straight support");
        }
        {
            const auto encode=[](const std::string& value){return std::to_string(value.size())+":"+value;};
            kernel::ViewerMesh mesh;auto edge=line("body-edge",{0,0,0},{10,0,0});edge.reference={"cut","body-edge","A"};mesh.edges={edge};
            kernel::ViewerPoint original{{0,0,0},{"profile","source-point","A"}};
            auto child=original;child.reference={"cut","boolean:cut:vertex:from:"+encode("profile")+encode("source-point")+encode("")+":at:faces:edges:edges","A"};
            mesh.original_references.points={original};mesh.points={child};auto v=view(mesh);
            MeasurementPickRequest request;request.mode=int(DimensionAttachmentKind::Point);
            auto picked=checked_candidates(v,{0,0},.01,request).front().attachment;
            require(picked.kind==DimensionAttachmentKind::Point&&picked.reference==kernel::EdgeReference{"profile","source-point","A"},"Point did not prefer persisted original ancestry");
            mesh.points.clear();capture_measurement_geometry(v,mesh);near(resolve_dimension_attachment(v,picked)->x,0);
            mesh.points={child};mesh.original_references.points.front().position.z=5;capture_measurement_geometry(v,mesh);
            require(checked_candidates(v,{0,0},.01,request).front().attachment.reference.owner_id=="cut","Projected coincidence merged distinct 3D points");
            mesh.original_references.points.front()=original;mesh.original_references.points.front().reference.instance_path="B";capture_measurement_geometry(v,mesh);
            require(checked_candidates(v,{0,0},.01,request).front().attachment.reference.owner_id=="cut","Point crossed occurrence ownership");
            mesh.original_references.points={original};mesh.points.front().reference.semantic_key="boolean:cut:vertex:at:new-faces:edges:new-edges";capture_measurement_geometry(v,mesh);
            require(checked_candidates(v,{0,0},.01,request).front().attachment.reference.owner_id=="cut","New intersection point acquired a nearby original identity");
        }
        {
            const auto split=[](kernel::EdgeReference parent,std::string owner) {
                const auto encode=[](const std::string& value){return std::to_string(value.size())+":"+value;};
                return kernel::EdgeReference{owner,"boolean:cut:split-edge:from:"+encode(parent.owner_id)+encode(parent.semantic_key)+encode("")+":between:faces:ends:vertices",parent.instance_path};
            };
            auto original=line("original",{0,0,0},{100,0,0});original.reference.instance_path="occurrence-A";
            auto fragment=original;fragment.points={{80,0,0},{60,0,0}};fragment.reference=split(original.reference,"cut-A");
            kernel::ViewerMesh mesh;mesh.original_references.edges={original};mesh.edges={fragment};
            auto v=view(mesh);MeasurementPickRequest request;request.mode=int(DimensionAttachmentKind::Line);request.lines_only=true;
            const auto offered=checked_candidates(v,{73,0},.1,request);
            require(!offered.empty(),"Split edge not offered");
            auto attachment=offered.front().attachment;
            require(attachment.reference==original.reference,"Split edge did not retain its original identity");
            near(attachment.parameter,.73);near(resolve_dimension_attachment(v,attachment)->x,73);
            require(!measurement_reference_geometry(v,original.reference).empty(),"Original reference lost split-edge highlight");
            auto d=make_drawing_dimension(v.id);d.attachments={attachment,{DimensionAttachmentKind::CurvePoint,original.reference,{},.1}};
            const auto saved=deserialize_drawing_dimensions(serialize_drawing_dimensions({d})).front();
            require(saved.attachments==d.attachments,"Original identity not persisted");
            // Removing the cutting feature restores the full original edge.
            mesh.edges={original};capture_measurement_geometry(v,mesh);v.projected_edges=project_edges(mesh,v.camera);
            near(resolve_dimension_attachment(v,saved.attachments.front())->x,73);
            // Nested split lineage is followed without merging occurrences.
            fragment.reference=split(split(original.reference,"cut-A"),"cut-B");mesh.edges={fragment};
            capture_measurement_geometry(v,mesh);v.projected_edges=project_edges(mesh,v.camera);
            require(checked_candidates(v,{73,0},.1,request).front().attachment.reference==original.reference,"Nested split did not reach original");
            mesh.original_references.edges.front().reference.instance_path="occurrence-B";
            capture_measurement_geometry(v,mesh);
            require(checked_candidates(v,{73,0},.1,request).front().attachment.reference==fragment.reference,"Split crossed occurrence ownership");
            mesh.original_references.edges.clear();capture_measurement_geometry(v,mesh);
            require(checked_candidates(v,{73,0},.1,request).front().attachment.reference==fragment.reference,"Missing parent discarded body reference");
            fragment.reference={"cut","boolean:cut:intersection:between:faces:ends:vertices","occurrence-A"};mesh.edges={fragment};
            mesh.original_references.edges={original};capture_measurement_geometry(v,mesh);v.projected_edges=project_edges(mesh,v.camera);
            require(checked_candidates(v,{73,0},.1,request).front().attachment.reference==fragment.reference,"Intersection incorrectly matched nearby original");
        }
        {
            kernel::ViewerMesh mesh;mesh.edges={line("point-priority",{0,0,0},{40,0,0})};
            auto v=view(mesh);
            for(double x:{.3,19.7,39.7}) {
                const auto offered=checked_candidates(v,{x,0},.5,{});
                require(offered.size()>=2&&offered.front().point_target,
                    "Drawing line precedes its nearby endpoint or midpoint");
                require(offered.front().attachment.kind==DimensionAttachmentKind::CurvePoint,
                    "Drawing characteristic point lost its curve attachment");
                require(std::ranges::any_of(offered,[](const auto& c){return c.attachment.kind==DimensionAttachmentKind::Line&&!c.point_target;}),
                    "Point priority removed the line from RMB cycling");
                MeasurementPickRequest request;request.lines_only=true;
                const auto lines=checked_candidates(v,{x,0},.5,request);
                require(!lines.empty()&&std::ranges::all_of(lines,[](const auto& c){return c.attachment.kind==DimensionAttachmentKind::Line&&!c.point_target;}),
                    "Point priority bypassed a line-only command contract");
            }
            require(!checked_candidates(v,{3,0},.5,{}).front().point_target,
                "Drawing point priority enlarged the point hit tolerance");
        }
        {
            kernel::ViewerMesh mesh;mesh.edges={line("first",{0,0,0},{20,0,0}),line("second",{0,0,0},{10,10*std::sqrt(3.),0})};
            auto v=view(mesh);auto angle=make_drawing_dimension(v.id,DrawingDimensionKind::Angular);
            angle.attachments={{DimensionAttachmentKind::Line,ref("first"),{},.5},{DimensionAttachmentKind::Line,ref("second"),{},.5}};
            validate_drawing_dimension(angle);refresh_drawing_dimension(v,angle);auto evaluation=evaluate_drawing_dimension(v,angle);
            require(evaluation.state==MeasurementState::Resolved&&!evaluation.angular_leaders[0],"Angular dimension did not resolve");near(evaluation.presentations[0].value,60);
            require(drawing_dimension_text(angle,evaluation.presentations[0])=="60°","Angle has wrong units");
            place_drawing_dimension(v,angle,0,{-10,10});evaluation=evaluate_drawing_dimension(v,angle);near(evaluation.presentations[0].value,120);
            place_drawing_dimension(v,angle,0,{10,5});evaluation=evaluate_drawing_dimension(v,angle);near(evaluation.presentations[0].value,60);
            {
                auto dragged=angle;const auto before=evaluate_drawing_dimension(v,dragged).presentations[0];
                const auto label=*before.label_position;
                drag_drawing_dimension(v,dragged,0,0,{4,7});
                const auto after=evaluate_drawing_dimension(v,dragged).presentations[0];
                near(after.label_position->x,label.x+4);near(after.label_position->y,label.y+7);
                near(std::hypot(after.line_first.x-after.witness_first.x,after.line_first.y-after.witness_first.y),
                    std::hypot(label.x+4-before.witness_first.x,label.y+7-before.witness_first.y));
                near(after.value,60);
            }
            const auto identity=angle.id,segment=angle.segments[0].id;const auto refs=angle.attachments;
            const auto replace=[&](kernel::ViewerMesh changed){capture_measurement_geometry(v,changed);v.projected_edges=project_edges(changed,v.camera);};
            auto trimmed=mesh;trimmed.edges[0].points={{12,0,0},{20,0,0}};replace(trimmed);refresh_drawing_dimension(v,angle);near(evaluate_drawing_dimension(v,angle).presentations[0].value,60);
            auto parallel=mesh;parallel.edges[1].points={{0,5,0},{20,5,0}};replace(parallel);refresh_drawing_dimension(v,angle);evaluation=evaluate_drawing_dimension(v,angle);
            require(evaluation.state==MeasurementState::Resolved&&evaluation.angular_leaders[0],"Parallel edges lost angular dimension");near(evaluation.presentations[0].value,0);
            place_drawing_dimension(v,angle,0,{25,15});evaluation=evaluate_drawing_dimension(v,angle);near(evaluation.presentations[0].label_position->x,25);near(evaluation.presentations[0].label_position->y,15);
            parallel.edges[1].points={{20,5,0},{0,5,0}};replace(parallel);refresh_drawing_dimension(v,angle);near(evaluate_drawing_dimension(v,angle).presentations[0].value,180);
            parallel.edges[1].points={{0,5,0},{20,5.00001,0}};replace(parallel);refresh_drawing_dimension(v,angle);evaluation=evaluate_drawing_dimension(v,angle);
            require(evaluation.angular_leaders[0]&&std::abs(evaluation.presentations[0].label_position->x)<100,"Nearly parallel angle flew off the sheet");
            replace(mesh);refresh_drawing_dimension(v,angle);const auto last=angle.segments[0].last_presentation;
            auto removed=mesh;removed.edges.erase(removed.edges.begin()+1);replace(removed);evaluation=evaluate_drawing_dimension(v,angle);
            require(evaluation.state==MeasurementState::Unresolved&&evaluation.presentations[0]==*last,"Missing angular reference lost its last presentation");
            require(drawing_dimension_text(angle,evaluation.presentations[0],true)=="60°","Broken angle replaced its last value with a question mark");
            auto curved=mesh;curved.edges[1].points={{0,0,0},{5,4,0},{10,10*std::sqrt(3.),0}};replace(curved);require(evaluate_drawing_dimension(v,angle).state==MeasurementState::Unresolved,"A changed curve silently remained a straight angular reference");
            replace(mesh);refresh_drawing_dimension(v,angle);near(evaluate_drawing_dimension(v,angle).presentations[0].value,60);
            require(angle.id==identity&&angle.segments[0].id==segment&&angle.attachments==refs,"Geometry changes replaced angular identities or references");
            require(deserialize_drawing_dimensions(serialize_drawing_dimensions({angle}))[0]==angle,"Angular dimension failed native persistence");
            angle.attachments[1]=angle.attachments[0];require(evaluate_drawing_dimension(v,angle).state==MeasurementState::Unresolved,"A line measured against itself was accepted");
        }
        {
            auto part=document::PartDocument::create_default();
            auto box=zima::test::rectangular_feature(part,{30,20,10});
            auto cut=zima::test::rectangular_feature(part,{5,5,20});cut.combine_mode=document::CombineMode::Subtract;part.history={box,cut};
            kernel::OcctKernel kernel;auto body=kernel.evaluate_history(part.kernel_operations()).back();
            auto actual=DrawingDocument::create_view(part.document_id,{},body.mesh,ViewOrientation::Top);
            MeasurementPickRequest request;request.mode=int(DimensionAttachmentKind::Line);
            require(!checked_candidates(actual,{-15,0},.5,request).empty(),
                "Calculated Part edge has no drawing dimension hover");
        }
        {
            auto axes = view({});
            ModelAnnotation first;
            first.kind=ModelAnnotationKind::Axis;first.visible=true;
            first.source={"part","hole","axis","first"};
            first.model_axis=std::array<kernel::Vec3,2>{{{10,10,-5},{10,10,5}}};
            first.model_envelope.include({5,5,-5});first.model_envelope.include({15,15,5});
            auto second=first;second.source.instance_path="second";
            second.model_axis=std::array<kernel::Vec3,2>{{{30,10,-5},{30,10,5}}};
            second.model_envelope={};second.model_envelope.include({25,5,-5});second.model_envelope.include({35,15,5});
            axes.model_annotations={first,second};
            MeasurementPickRequest request;
            request.mode=int(DimensionAttachmentKind::Center);
            auto picked=checked_candidates(axes,{15,10},.6,request);
            require(!picked.empty()&&picked[0].attachment.kind==DimensionAttachmentKind::Center&&
                    picked[0].attachment.reference.instance_path=="first","End-on axis arm did not offer its centre");
            near(picked[0].position.x,10);
            request.mode=int(DimensionAttachmentKind::Center);
            auto other=checked_candidates(axes,{30,10},.6,request);
            require(!other.empty()&&other[0].attachment.reference.instance_path=="second","Repeated axes share a reference");
            auto dimension=make_drawing_dimension(axes.id);
            dimension.attachments={picked[0].attachment,other[0].attachment};
            near(evaluate_drawing_dimension(axes,dimension).presentations[0].value,20);
            axes.model_annotations[0].visible=false;
            require(checked_candidates(axes,{10,10},.6,request).empty(),"Erased axis is offered");
            near(evaluate_drawing_dimension(axes,dimension).presentations[0].value,20);
            axes.model_annotations=deserialize_model_annotations(serialize_model_annotations(axes.model_annotations));
            dimension=deserialize_drawing_dimensions(serialize_drawing_dimensions({dimension})).front();
            near(evaluate_drawing_dimension(axes,dimension).presentations[0].value,20);
            axes.model_annotations[0].visible=true;
            axes.camera={{1,0,0},{0,0,1},{0,-1,0}};
            request={};request.lines_only=true;
            picked=checked_candidates(axes,{10,3},.6,request);
            require(!picked.empty()&&picked[0].attachment.kind==DimensionAttachmentKind::Line,"Side-on axis not offered as a line");
            require(resolve_dimension_attachment(axes,picked[0].attachment).has_value(),"Picked axis line does not resolve");
            axes.camera={{1,0,0},{0,1,0},{0,0,1}};
            require(!checked_candidates(axes,{15,10},.6,request).empty(),"End-on axis cross did not offer its displayed stroke");
            request={};request.circles_only=true;
            require(checked_candidates(axes,{10,10},.6,request).empty(),"Axis offered as a measured circle");
            axes.model_annotations[0].unresolved=true;
            require(evaluate_drawing_dimension(axes,dimension).state==MeasurementState::Unresolved,"Lost axis silently rebound");
        }
        kernel::ViewerMesh mesh;
        mesh.edges = {line("bottom", {0, 0, 0}, {40, 0, 0}), line("top", {0, 20, 0}, {40, 20, 0}),
                      line("right", {40, 0, 0}, {40, 20, 0}), circle("hole", 20, 10, 5),
                      circle("neighbor", 28, 10, 5)};
        auto v = view(mesh);
        {
            auto ordinate_view=view({});
            ordinate_view.measurement_geometry=share_measurement_geometry({{}, {
                {ref("zero"),{0,0,0}}, {ref("ten"),{0,10,0}},
                {ref("twenty-five"),{0,25,0}}, {ref("forty"),{0,40,0}},
                {ref("before"),{0,-5,0}}}});
            auto running=make_drawing_dimension(ordinate_view.id,DrawingDimensionKind::Chain);
            running.direction=DimensionDirection::Vertical;
            running.attachments={{DimensionAttachmentKind::Point,ref("zero")},
                {DimensionAttachmentKind::Point,ref("ten")}};
            extend_dimension_chain(running,false,{DimensionAttachmentKind::Point,ref("twenty-five")});
            extend_dimension_chain(running,false,{DimensionAttachmentKind::Point,ref("forty")});
            for(double scale:{.5,1.,2.}) {
                ordinate_view.scale=scale;
                place_drawing_dimension(ordinate_view,running,0,{-8,10});
                const auto result=evaluate_drawing_dimension(ordinate_view,running);
                for(std::size_t i=0;i<3;++i) {
                    near(result.presentations[i].value,std::array{10.,25.,40.}[i]);
                    near(result.presentations[i].line_first.x,-8);
                    near(result.presentations[i].line_second.x,-8);
                    near(result.presentations[i].line_first.y,0);
                    near(result.presentations[i].label_position->y,std::array{10.,25.,40.}[i]);
                }
            }
            drag_drawing_dimension(ordinate_view,running,1,2,{-3,0});
            for(const auto& shown:evaluate_drawing_dimension(ordinate_view,running).presentations)
                near(shown.line_second.x,-11);
            extend_dimension_chain(running,true,{DimensionAttachmentKind::Point,ref("before")});
            const auto result=evaluate_drawing_dimension(ordinate_view,running);
            require(running.anchor_attachment==1,"Prepending moved the running zero");
            for(std::size_t i=0;i<4;++i)near(result.presentations[i].value,std::array{5.,10.,25.,40.}[i]);
            refresh_drawing_dimension(ordinate_view,running);
            auto roundtrip=deserialize_drawing_dimensions(serialize_drawing_dimensions({running}));
            require(roundtrip.front()==running,"Running dimension lost its datum or layouts on persistence");
            for(std::size_t removed=0;removed<running.segments.size();++removed) {
                auto reduced=running;
                const auto datum=running.attachments[running.anchor_attachment];
                const auto removed_id=reduced.segments[removed].id;
                require(erase_dimension_branch(ordinate_view,reduced,removed_id),"Branch was not removed");
                validate_drawing_dimension(reduced);
                require(reduced.attachments.front()==datum,"Branch deletion changed the datum reference");
                const auto measured=evaluate_drawing_dimension(ordinate_view,reduced);
                for(std::size_t i=0;i<reduced.segments.size();++i) {
                    const auto original_index=i<removed?i:i+1;
                    require(reduced.segments[i].id==running.segments[original_index].id,"Branch deletion reassigned segment identity");
                    near(measured.presentations[i].value,result.presentations[original_index].value);
                    near(measured.presentations[i].line_first.x,result.presentations[original_index].line_first.x);
                }
                while(!reduced.chain_datum_only)require(erase_dimension_branch(ordinate_view,reduced,reduced.segments.back().id),"Cannot remove final branch");
                require(evaluate_drawing_dimension(ordinate_view,reduced).presentations.front().value==0,"Final branch deletion did not retain zero");
                extend_dimension_chain(reduced,false,{DimensionAttachmentKind::Point,ref("forty")});
                require(!reduced.chain_datum_only&&reduced.segments.size()==1,"Adding first branch kept the direction point as a branch");
                near(evaluate_drawing_dimension(ordinate_view,reduced).presentations.front().value,40);
            }
        }
        auto d = make_drawing_dimension(v.id);
        d.attachments = {{DimensionAttachmentKind::Line, ref("bottom"), {}, .5},
                         {DimensionAttachmentKind::Line, ref("top"), {}, .5}};
        auto evaluated = evaluate_drawing_dimension(v, d);
        require(evaluated.state == MeasurementState::Resolved, "Parallel line measurement missing");
        near(evaluated.presentations[0].value, 20);
        d.attachments[1].reference = ref("right");
        require(evaluate_drawing_dimension(v, d).state == MeasurementState::Unresolved,
                "Nonparallel lines accepted");
        d.attachments[1] = {DimensionAttachmentKind::Center, ref("hole")};
        near(evaluate_drawing_dimension(v, d).presentations[0].value, 10);
        d.attachments[1] = {DimensionAttachmentKind::Tangent, ref("hole"), {}, 0, 1};
        near(evaluate_drawing_dimension(v, d).presentations[0].value, 15);
        d.attachments[1].side = -1;
        near(evaluate_drawing_dimension(v, d).presentations[0].value, 5);
        d.direction = DimensionDirection::Parallel;
        d.parallel_reference = ref("right");
        near(evaluate_drawing_dimension(v, d).presentations[0].value, 5);
        d.parallel_reference = ref("missing");
        require(!evaluate_drawing_dimension(v, d).direction_resolved, "Lost direction was silently replaced");
        d.direction = DimensionDirection::Horizontal;
        d.attachments = {{DimensionAttachmentKind::CurvePoint, ref("bottom"), {}, 0},
                         {DimensionAttachmentKind::CurvePoint, ref("bottom"), {}, 1}};
        near(evaluate_drawing_dimension(v, d).presentations[0].value, 40);
        const double angle = std::numbers::pi / 3;
        v.camera = {{std::cos(angle), 0, std::sin(angle)}, {0, 1, 0}, {-std::sin(angle), 0, std::cos(angle)}};
        near(evaluate_drawing_dimension(v, d).presentations[0].value, 20); // 40*cos(60°), not true 3D length.
        v = view(mesh);
        d.view_id = v.id;
        d.style.prefix = "2×";
        require(make_drawing_dimension(v.id).style.suffix.empty(),"New Drawing dimensions must omit mm");
        ModelAnnotation displayed;displayed.model_dimension=kernel::ViewerDimension{};
        displayed.model_dimension->value=40;displayed.model_dimension->unit_suffix=" mm";
        require(project_model_annotation(v,displayed).text=="40","Transferred model dimension displays mm");
        require(displayed.model_dimension->unit_suffix==" mm","Drawing changed model units");
        d.style.suffix = " mm";
        d.style.decimals = 1;
        d.style.tolerance_mode = "symmetric";
        d.style.symmetric_tolerance = "0.2";
        require(drawing_dimension_text(d, evaluate_drawing_dimension(v, d).presentations[0]) ==
                    "2×40 ±0,2",
                "Text/tolerance format diverged");
        d.style.tolerance_mode="basic";
        require(drawing_dimension_text(d,evaluate_drawing_dimension(v,d).presentations[0])=="2×40","Basic Drawing dimension contains tolerances");
        require(deserialize_drawing_dimensions(serialize_drawing_dimensions({d}))==std::vector{d},"Basic Drawing dimension persistence lost style");
        d.style.tolerance_mode="symmetric";
        place_drawing_dimension(v, d, 0, {20, 30});
        refresh_drawing_dimension(v, d);
        const auto original = evaluate_drawing_dimension(v, d).presentations[0];
        const auto segment = d.segments[0];
        extend_dimension_chain(d, true, {DimensionAttachmentKind::CurvePoint, ref("top"), {}, 0});
        require(d.anchor_attachment == 1 && d.segments[1] == segment,
                "Prepending replaced original segment/layout");
        auto chain = evaluate_drawing_dimension(v, d);
        near(chain.presentations[1].line_first.y, original.line_first.y);
        near(chain.presentations[1].value, 40);
        extend_dimension_chain(d, false, {DimensionAttachmentKind::Center, ref("neighbor")});
        chain = evaluate_drawing_dimension(v, d);
        near(chain.presentations[2].value, 28); // All ordinates use the original zero.
        refresh_drawing_dimension(v, d);
        const auto before_missing = d;
        const auto intact = v.measurement_geometry;
        auto damaged_geometry=*intact;
        damaged_geometry.curves.pop_back();
        v.measurement_geometry=share_measurement_geometry(std::move(damaged_geometry));
        const auto missing = evaluate_drawing_dimension(v, d);
        require(missing.state == MeasurementState::Unresolved && !missing.resolved_attachments.back(),
                "Broken reference not marked");
        require(drawing_dimension_text(d, missing.presentations.back(), true) == "2×28 ±0,2",
                "Broken dimension did not preserve its last numeric value");
        v.measurement_geometry=intact;
        require(evaluate_drawing_dimension(v, d).state == MeasurementState::Resolved && d == before_missing,
                "Restored binding lost presentation");
        const auto serialized = serialize_drawing_dimensions({d});
        require(deserialize_drawing_dimensions(serialized) == std::vector{d},
                "Dimension persistence lost references/style/layout");
        auto duplicate = nlohmann::json::parse(serialized);
        duplicate.push_back(duplicate[0]);
        bool rejected = false;
        try {
            deserialize_drawing_dimensions(duplicate.dump());
        } catch (...) {
            rejected = true;
        }
        require(rejected, "Duplicate dimension identity accepted");
        const auto geometry = serialize_measurement_geometry(v);
        auto copy = v;
        copy.measurement_geometry=share_measurement_geometry({});
        deserialize_measurement_geometry(copy, geometry);
        require(copy.measurement_geometry->curves == v.measurement_geometry->curves,
                "Measurement source geometry changed on disk");

        // Both branches and exact tangency are deterministic, including intersections
        // beyond the original finite line segment.
        auto curves = projected_measurement_curves(v);
        auto intersections = dimension_intersections(curves[3], curves[4]);
        require(intersections.size() == 2, "Two circle intersections missing");
        for (auto [p, t] : intersections) {
            near(p.x, 24);
            near(std::abs(p.y - 10), 3);
        }
        auto touch_mesh = mesh;
        touch_mesh.edges[4] = circle("neighbor", 30, 10, 5);
        auto touching = view(touch_mesh);
        auto touch_curves = projected_measurement_curves(touching);
        require(dimension_intersections(touch_curves[3], touch_curves[4]).size() == 1,
                "Tangent circles lost intersection");
        touching.camera = {{.5, 0, std::sqrt(.75)}, {0, 1, 0}, {-std::sqrt(.75), 0, .5}};
        touch_curves = projected_measurement_curves(touching);
        auto ellipse_contact = dimension_intersections(touch_curves[3], touch_curves[4]);
        require(ellipse_contact.size() == 1, "Tangent projected ellipses lost intersection");
        near(ellipse_contact[0].first.x, 12.5);
        touching.camera = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        touch_mesh.edges.push_back(line("short", {-5, 10, 0}, {-4, 10, 0}));
        touching = view(touch_mesh);
        touch_curves = projected_measurement_curves(touching);
        intersections = dimension_intersections(touch_curves.back(), touch_curves[3]);
        require(intersections.size() == 2 && intersections[0].second != intersections[1].second,
                "Extrapolated intersection branches collapsed");
        for (auto [point, parameter] : intersections) {
            DimensionAttachment a{DimensionAttachmentKind::Intersection, ref("short"), ref("hole"),
                                  parameter};
            const auto resolved = resolve_dimension_attachment(touching, a);
            require(resolved.has_value(), "Stored intersection missing");
            near(resolved->x, point.x);
        }
        {
            ProjectedMeasurementCurve first, second;
            first.source = ref("ellipse-a");
            second.source = ref("ellipse-b");
            first.center = second.center = Point2{};
            first.cosine_axis = {5, 0};
            first.sine_axis = {0, 2};
            second.cosine_axis = {2, 0};
            second.sine_axis = {0, 5};
            for (int i = 0; i <= 96; ++i) {
                const double t = 2 * std::numbers::pi * i / 96;
                first.points.push_back({5 * std::cos(t), 2 * std::sin(t)});
                second.points.push_back({2 * std::cos(t), 5 * std::sin(t)});
            }
            const auto crossings = dimension_intersections(first, second);
            require(crossings.size() == 4, "Quartic conic intersection lost a branch");
            for (auto [p, t] : crossings) {
                near(std::abs(p.x), 10 / std::sqrt(29.));
                near(std::abs(p.x), std::abs(p.y));
            }
            second = first;
            second.source = ref("coincident-ellipse");
            require(dimension_intersections(first, second).empty(),
                    "Coincident curves offered arbitrary intersection");
        }
        MeasurementPickRequest request;
        request.mode = int(DimensionAttachmentKind::Center);
        auto offered = checked_candidates(v, {25, 10}, .6, request);
        require(!offered.empty() && offered[0].attachment.reference == ref("hole"),
                "Centre not offered on circular outline");
        near(offered[0].position.x, 20);
        request = {};
        request.parallel_line = ref("bottom");
        offered = checked_candidates(v, {40, 10}, .6, request);
        require(std::ranges::none_of(offered,
                                     [](const auto &p) {
                                         return p.attachment.kind == DimensionAttachmentKind::Line &&
                                                p.attachment.reference == ref("right");
                                     }),
                "Picker offered nonparallel second line");
        request = {};
        offered = checked_candidates(v, {0, 0}, .6, request);
        require(!offered.empty() && offered[0].attachment.kind == DimensionAttachmentKind::CurvePoint,
                "Endpoint did not take precedence over whole line");
        request = {};
        request.mode = int(DimensionAttachmentKind::Intersection);
        request.intersection_first = ref("hole");
        offered = checked_candidates(v, {24, 13}, .6, request);
        require(!offered.empty() && offered[0].attachment.other_reference.valid(),
                "Intersection picker discarded its second reference");

        for (auto kind : {DrawingDimensionKind::Radius, DrawingDimensionKind::Diameter}) {
            auto radius = make_drawing_dimension(v.id, kind);
            radius.attachments = {{DimensionAttachmentKind::CurvePoint, ref("hole"), {}, .125}};
            auto value = evaluate_drawing_dimension(v, radius);
            near(value.presentations[0].value, kind == DrawingDimensionKind::Radius ? 5 : 10);
            const auto original_radius = radius;
            v.camera = {{1, 0, 0}, {0, .5, std::sqrt(.75)}, {0, -std::sqrt(.75), .5}};
            require(evaluate_drawing_dimension(v, radius).state == MeasurementState::Hidden,
                    "R/diameter shown on ellipse");
            v.camera = {{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}};
            require(evaluate_drawing_dimension(v, radius).state == MeasurementState::Resolved &&
                        radius == original_radius,
                    "In-plane view rotation hid or mutated radius");
            v.camera = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            for (int mode = 0; mode < 3; ++mode) {
                auto source = evaluate_drawing_dimension(v, radius).presentations[0];
                const auto rim = source.witness_second;
                drag_drawing_dimension(v, radius, 0, 0, {-12, 3});
                source = evaluate_drawing_dimension(v, radius).presentations[0];
                require(source.witness_second != rim, "Text grip did not rotate radius arrow");
                near(source.label_position->z, 0);
                drag_drawing_dimension(v, radius, 0, 1, {-1, 2});
                source = evaluate_drawing_dimension(v, radius).presentations[0];
                require(source.witness_second != rim, "Arrow grip cannot move around radius");
                near(std::hypot(source.witness_second.x - 20, source.witness_second.y - 10), 5);
                near(source.value, kind == DrawingDimensionKind::Radius ? 5 : 10);
                kernel::cycle_dimension_presentation(radius.segments[0].layout, source.kind);
            }
        }
        std::cout << "Projected measurements, C/T/intersections, chain ends, lost bindings, persistence, "
                     "candidates and radius grips passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
