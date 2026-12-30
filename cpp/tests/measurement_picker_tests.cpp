#include "edit_published_geometry.hpp"
#include <zima/drawing/measurement_dimension.hpp>
#include "../modules/drawing/src/drawing_projection.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <random>
#include <numbers>
#include "drawing_imported_plate_fixture.hpp"
#include <stdexcept>
using namespace zima::drawing;
namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
void compare(MeasurementPicker& picker,const DrawingView& view,Point2 p,double tolerance,
             const MeasurementPickRequest& request) {
    const auto expected=measurement_candidates(view,p,tolerance,request);
    const auto actual=picker.candidates(view,p,tolerance,request);
    require(expected.size()==actual.size(),"Prepared picker changed candidate count");
    for(std::size_t i=0;i<actual.size();++i) {
        require(expected[i].attachment==actual[i].attachment,"Prepared picker changed reference/order/side");
        require(expected[i].position==actual[i].position&&expected[i].distance==actual[i].distance&&
                expected[i].point_target==actual[i].point_target,"Prepared picker changed exact contact or priority");
        require(std::signbit(expected[i].position.x)==std::signbit(actual[i].position.x)&&
                std::signbit(expected[i].position.y)==std::signbit(actual[i].position.y),"Prepared picker changed contact coordinate signs");
    }
}
DrawingView fixture() {
    DrawingView view;view.camera={{1,0,0},{0,1,0},{0,0,1}};
    MeasurementGeometry geometry;
    for(int i=0;i<40;++i) {
        const zima::kernel::EdgeReference ref{"source","edge-"+std::to_string(i),i%2?"one":"two"};
        const double x=(i%10)*20,y=(i/10)*20;
        MeasurementCurve curve;curve.source=ref;curve.line=i%3!=0;
        if(curve.line)curve.points={{x,y,0},{x+10,y+5,0}};
        else {
            curve.circle=MeasurementCircle{{x,y,0},{0,0,1},{1,0,0},5};
            for(int j=0;j<=32;++j){const double a=j*2*std::acos(-1.)/32;curve.points.push_back({x+5*std::cos(a),y+5*std::sin(a),0});}
        }
        ProjectedEdge edge;edge.source=ref;edge.hidden=i%5==0;edge.tangent=i%7==0;
        for(auto p:curve.points)edge.points.push_back({p.x,p.y});
        zima::test::edit_published(view.projected_edges,[&](auto& values){values.push_back(edge);});geometry.curves.push_back(curve);
        geometry.points.push_back({{"source","point-"+std::to_string(i),ref.instance_path},curve.points.front()});
    }
    view.measurement_geometry=share_measurement_geometry(std::move(geometry));
    ModelAnnotation axis;axis.kind=ModelAnnotationKind::Axis;axis.visible=true;
    axis.source={"doc","axis","axis","one"};axis.model_axis=std::array<zima::kernel::Vec3,2>{{{0,0,0},{0,10,0}}};
    view.model_annotations.push_back(axis);return view;
}
void verify_tangent_arc_outline() {
    DrawingView view;
    view.camera={{1,0,0},{0,1,0},{0,0,1}};
    view.tangent_edge_style=TangentEdgeStyle::Hidden;
    MeasurementCurve arc;
    arc.source={"body","rim","profile"};
    arc.circle=MeasurementCircle{{0,0,3},{0,0,1},{1,0,0},50};
    ProjectedEdge tangent;
    tangent.source=arc.source;tangent.tangent=true;
    for(int i=0;i<=12;++i) {
        const double a=i*std::numbers::pi/24;
        const Point2 p{50*std::cos(a),50*std::sin(a)};
        arc.points.push_back({p.x,p.y,3});
        tangent.points.push_back(p);tangent.vertex_depths.push_back(3);
    }
    MeasurementGeometry geometry;geometry.curves.push_back(arc);
    view.measurement_geometry=share_measurement_geometry(std::move(geometry));
    ProjectedEdge outline;outline.silhouette=true;
    outline.points={tangent.points[6],tangent.points[5]};outline.vertex_depths={3,3};
    const auto publish=[&] {
        zima::test::edit_published(view.projected_edges,[&](auto& edges){edges={tangent,outline};});
    };
    publish();
    MeasurementPicker picker;
    const double t=5.3/12,angle=t*std::numbers::pi/2;
    const Point2 hit{50*std::cos(angle),50*std::sin(angle)};
    const auto check=[&](bool offered) {
        for(int mode=0;mode<3;++mode) {
            MeasurementPickRequest request;request.automatic_dimension=mode==0;
            request.circles_only=mode!=0;request.cylinder_diameters=mode==2;
            compare(picker,view,hit,.2,request);
            const auto contacts=picker.candidates(view,hit,.2,request);
            require(contacts.size()==std::size_t(offered),"Tangent arc needs a matching displayed outline");
            if(!offered)continue;
            const auto& a=contacts.front().attachment;
            require(a.reference==arc.source&&a.kind==DimensionAttachmentKind::CurvePoint&&
                std::abs(a.parameter-t)<1.e-12&&automatic_dimension_kind(view,a,nullptr,3)==DrawingDimensionKind::Radius,
                "Radial pick lost the original occurrence, arc parameter or automatic type");
            require(picker.candidates(view,tangent.points[9],.2,request).empty(),"Non-outline tangent arc was offered");
        }
        const auto fragments=measurement_reference_geometry(view,arc.source);
        require(fragments==picker.contact_geometry(view,arc.source,false),"Cached highlight differs from the measured outline");
        require(fragments.size()==std::size_t(offered)&&(!offered||fragments.front().size()==2),
            "Highlight did not follow only the matching fragment");
    };
    check(true);
    outline.vertex_depths.front()=4;publish();check(false);
    outline.vertex_depths.front()=3;outline.points.back().x+=.001;publish();check(false);
    outline.points.back()=tangent.points[5];outline.silhouette=false;publish();check(false);
    outline.silhouette=true;publish();check(true);
}
void verify() {
    auto view=fixture();MeasurementPicker picker;std::mt19937 random(42);
    std::uniform_real_distribution<double> x(-10,210),y(-10,90);
    const auto check=[&] {
        for(int mode=-1;mode<=int(DimensionAttachmentKind::Intersection);++mode) {
            MeasurementPickRequest request;request.mode=mode;request.tangent_direction={.6,.8};request.tangent_origin=Point2{-5,-7};
            for(int i=0;i<35;++i)compare(picker,view,{x(random),y(random)},2,request);
            for(const auto& e:view.projected_edges)compare(picker,view,e.points.front(),.1,request);
        }
        MeasurementPickRequest request;request.circles_only=true;compare(picker,view,{0,0},2,request);
        request={};request.mode=int(DimensionAttachmentKind::Point);compare(picker,view,{25,2.5},.1,request);
        const auto contact=picker.candidates(view,{25,2.5},.1,request);
        require(std::ranges::none_of(contact,[](const auto& c){return c.attachment.kind==DimensionAttachmentKind::Line;}),
                "Point-pair request still offers whole lines");
        request.mode=int(DimensionAttachmentKind::Line);compare(picker,view,{25,2.5},.1,request);
        request={};request.mode=int(DimensionAttachmentKind::CurvePoint);request.curve_contacts=true;
        compare(picker,view,{26.4,3.2},.1,request);
        request={};request.lines_only=true;request.parallel_line=view.projected_edges[1].source;compare(picker,view,{25,2},2,request);
        request={};request.intersection_first=view.projected_edges[1].source;
        for(int i=0;i<40;++i)compare(picker,view,{x(random),y(random)},2,request);
    };
    check();view.display_style=DisplayStyle::HiddenEdges;check();
    view.tangent_edge_style=TangentEdgeStyle::Hidden;check();
    view.breaks.push_back({"break",false,22,7,2});check();
    view.scale=.25;check();view.model_annotations.front().visible=false;check();
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.front().points.front().x+=3;});check();
    auto packet=*view.measurement_geometry;packet.curves.front().points.front().x+=4;
    view.measurement_geometry=share_measurement_geometry(std::move(packet));check();
    view.camera.horizontal={0,1,0};view.camera.vertical={1,0,0};check();
    view.camera.horizontal.z=-0.;check();
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.front().vertex_depths.assign(view.projected_edges.front().points.size(),-0.);});check();
    zima::test::edit_published(view.projected_edges,[&](auto& values){values.front().thread_leadin=true;});check();view.show_thread_leadins=true;check();
    // Position/zoom do not alter view-local contacts; the caller transforms the cursor.
    view.x+=100;view.y-=100;check();
    // Depth data is read live even when prepared curve inputs remain identical.
    view=fixture();view.display_style=DisplayStyle::VisibleEdges;
    view.output_source=std::make_shared<zima::kernel::ViewerMesh>();
    zima::test::edit_published(view.projected_edges,[&](auto& values){for(auto& e:values)e.vertex_depths.assign(e.points.size(),0);});
    compare(picker,view,{25,2.5},2,{});
    require(!picker.candidates(view,{25,2.5},2,{}).empty(),"Depth fixture has no visible contact");
    ProjectedTriangle triangle;triangle.points={Point2{0,-20},Point2{200,-20},Point2{0,200}};triangle.vertex_depths={1,1,1};
    zima::test::edit_published(view.projected_triangles,[&](auto& values){values.push_back(triangle);});compare(picker,view,{25,2.5},2,{});
    require(picker.candidates(view,{25,2.5},2,{}).empty(),"New foreground triangle did not occlude cached contacts");
    zima::test::edit_published(view.projected_triangles,[&](auto& values){values.front().vertex_depths={-1,-1,-1};});compare(picker,view,{25,2.5},2,{});
    require(!picker.candidates(view,{25,2.5},2,{}).empty(),"Changed depth did not restore cached contacts");

    // Exercise both coarse and fine depth cells with the contact on a cell
    // boundary. Compare the full ordered result with the linear traversal.
    zima::test::edit_published(view.projected_triangles,[&](auto& values){
        for(int i=0;i<32*32;++i) {
            const double x=25+(i%32-16)*16,y=2.5+(i/32-16)*16;
            auto tile=triangle;
            tile.points={Point2{x,y},Point2{x+16,y},Point2{x,y+16}};
            tile.vertex_depths={-1,-1,-1};values.push_back(tile);
        }
        auto cover=triangle;
        cover.points={Point2{24,2},Point2{26,2},Point2{25,3}};
        values.push_back(cover);
    });
    compare(picker,view,{25,2.5},2,{});
    require(picker.candidates(view,{25,2.5},2,{}).empty(),"Fine cell missed an occluding face");
    zima::test::edit_published(view.projected_triangles,[&](auto& values){
        values.back().vertex_depths={1e-6,1e-6,1e-6};
    });
    compare(picker,view,{25,2.5},2,{});
    require(!picker.candidates(view,{25,2.5},2,{}).empty(),"Contact at depth tolerance hidden");
    zima::test::edit_published(view.projected_triangles,[&](auto& values){values.front()=triangle;});
    compare(picker,view,{25,2.5},2,{});
    require(picker.candidates(view,{25,2.5},2,{}).empty(),"Coarse cell missed an occluding face");
    view.output_source.reset();compare(picker,view,{25,2.5},2,{});
    require(!picker.candidates(view,{25,2.5},2,{}).empty(),"Removed depth source still occludes contacts");
    auto points=*view.measurement_geometry;
    points.points.insert(points.points.begin(),{{"source","coincident","one"},{20+1e-8,0,1}});
    points.points.insert(points.points.begin(),{{"source","other-instance","two"},{20,0,0}});
    view.measurement_geometry=share_measurement_geometry(std::move(points));
    compare(picker,view,{20,0},.1,{});
    const auto offers=picker.candidates(view,{20,0},.1,{});
    require(std::ranges::any_of(offers,[](const auto& hit){return hit.attachment.reference.semantic_key=="coincident";}),
            "First coincident point in the selected occurrence lost its priority");
    DimensionAttachment endpoint;
    endpoint.kind=DimensionAttachmentKind::CurvePoint;
    endpoint.reference=view.measurement_geometry->curves[1].source;endpoint.parameter=0.;
    const auto expected=resolve_dimension_attachment(view,endpoint);
    auto large=*view.measurement_geometry;
    for(int i=0;i<320;++i) {
        auto extra=large.curves[1];extra.source.instance_path="other-"+std::to_string(i);
        large.curves.push_back(std::move(extra));
    }
    view.measurement_geometry=share_measurement_geometry(large);
    require(expected&&resolve_dimension_attachment(view,endpoint)==expected,"Indexed support changed the occurrence");
    std::ranges::reverse(large.curves);
    view.measurement_geometry=share_measurement_geometry(std::move(large));
    require(resolve_dimension_attachment(view,endpoint)==expected,"New measurement packet reused stale curve indices");
    view.camera.horizontal={0,1,0};view.camera.vertical={1,0,0};
    const auto rotated=resolve_dimension_attachment(view,endpoint);
    require(rotated&&rotated->x==expected->y&&rotated->y==expected->x,"Support index retained a previous camera");
}
void verify_ancestry_and_axis_crosses() {
    using zima::kernel::EdgeReference;
    DrawingView view;view.camera={{1,0,0},{0,1,0},{0,0,1}};view.display_style=DisplayStyle::HiddenEdges;
    MeasurementGeometry geometry;
    const auto child=[](const EdgeReference& parent,const std::string& owner) {
        const auto field=[](const std::string& value){return std::to_string(value.size())+":"+value;};
        return EdgeReference{owner,"boolean:cut:split-edge:from:"+field(parent.owner_id)+field(parent.semantic_key)+field(parent.instance_path)+":between:a:b",parent.instance_path};
    };
    for(const std::string path:{"one","two"}) {
        EdgeReference parent{"authored","straight",path};
        MeasurementCurve curve;curve.source=parent;curve.line=true;curve.points={{0,0,0},{30,0,0}};geometry.curves.push_back(curve);
        const auto first=child(parent,"cut"),second=child(first,"cut-again");
        ProjectedEdge a;a.source=second;a.points={{0,0},{8,0}};zima::test::edit_published(view.projected_edges,[&](auto& values){values.push_back(a);});
        a.source=first;a.points={{20,0},{30,0}};zima::test::edit_published(view.projected_edges,[&](auto& values){values.push_back(a);});
        ModelAnnotation axis;axis.source={"source","axis","shaft",path};axis.kind=ModelAnnotationKind::Axis;
        axis.model_axis=std::array<zima::kernel::Vec3,2>{{{15,0,0},{0,0,1}}};axis.visible=true;view.model_annotations.push_back(axis);
    }
    view.measurement_geometry=share_measurement_geometry(std::move(geometry));
    MeasurementPicker picker;
    for(bool broken:{false,true}) {
        if(broken)view.breaks.push_back({"break",false,3,3,1});
        for(int mode=-1;mode<=int(DimensionAttachmentKind::Intersection);++mode) {
            MeasurementPickRequest request;request.mode=mode;
            for(double x:{0.,2.,7.,15.,22.,27.,30.})for(double y:{0.,.25,3.})compare(picker,view,{x,y},.5,request);
        }
    }
    std::cout<<"Prepared picker: repeated occurrences, nested Boolean ancestry, axis crosses and breaks match the common full traversal\n";
}
void verify_visible_straight_supports() {
    DrawingView view;view.camera={{1,0,0},{0,1,0},{0,0,1}};
    view.display_style=DisplayStyle::VisibleEdges;
    view.output_source=std::make_shared<zima::kernel::ViewerMesh>();
    MeasurementGeometry geometry;
    MeasurementCurve curve;curve.source={"source","partially-covered-line",{}};curve.line=true;curve.points={{0,0,0},{20,0,0}};
    geometry.curves={curve};view.measurement_geometry=share_measurement_geometry(geometry);
    ProjectedEdge edge;edge.source=curve.source;edge.points={{0,0},{20,0}};edge.vertex_depths={0,0};view.projected_edges={edge};
    ProjectedTriangle triangle;triangle.points={Point2{6,-2},Point2{14,-2},Point2{10,2}};triangle.vertex_depths={1,1,1};view.projected_triangles={triangle};
    MeasurementPicker picker;MeasurementPickRequest request;request.mode=int(DimensionAttachmentKind::Line);
    compare(picker,view,{2,0},.1,request);
    const auto visible=picker.candidates(view,{2,0},.1,request);
    require(!visible.empty(),"Visible end of a line cannot be dimensioned when its midpoint is covered");
    require(visible.front().attachment.parameter==.5&&visible.front().position==Point2{10,0},"Visibility changed the persisted line contact");
    require(picker.candidates(view,{10,0},.1,request).empty(),"Covered line portion was offered as visible");

    curve.source={"source","edge-on-rim",{}};curve.line=false;curve.circle=MeasurementCircle{{0,0,0},{0,1,0},{1,0,0},5};curve.points.clear();
    edge.source=curve.source;edge.points.clear();edge.vertex_depths.clear();
    for(int i=0;i<=64;++i) {
        const double angle=2*std::acos(-1.)*i/64;
        curve.points.push_back({5*std::cos(angle),0,-5*std::sin(angle)});
        edge.points.push_back({curve.points.back().x,0});edge.vertex_depths.push_back(curve.points.back().z);
    }
    geometry.curves={curve};view.measurement_geometry=share_measurement_geometry(geometry);view.projected_edges={edge};
    triangle.points={Point2{-10,-4},Point2{10,-4},Point2{0,4}};triangle.vertex_depths={0,0,0};view.projected_triangles={triangle};
    compare(picker,view,{2,0},.1,request);
    require(!picker.candidates(view,{2,0},.1,request).empty(),"Rear half of an edge-on circle hid its visible front half");
    zima::test::edit_published(view.projected_triangles,[&](auto& values){values.front().vertex_depths={6,6,6};});
    require(picker.candidates(view,{2,0},.1,request).empty(),"Fully covered edge-on circle was offered as visible");
    view.display_style=DisplayStyle::HiddenEdges;
    require(!picker.candidates(view,{2,0},.1,request).empty(),"Hidden-edge mode lost a covered circle");
}
void verify_imported_plate_dimension() {
    using namespace zima;
    const auto original=test::imported_plate_dimension_view();
    unsigned cases{};
    for(double angle:{0.,std::numbers::pi/2,std::numbers::pi/6})for(bool reverse:{false,true})for(double scale:{.1,1.}) {
        auto view=original;view.scale=scale;
        const double c=std::cos(angle),s=std::sin(angle);
        view.camera.horizontal={-c,s,0};view.camera.vertical={s,c,0};
        auto edges=original.projected_edges.get();
        for(auto& e:edges)for(auto& p:e.points)p={c*p.x+s*p.y,-s*p.x+c*p.y};
        view.projected_edges=std::move(edges);
        auto d=make_drawing_dimension(view.id);
        for(int i=0;i<2;++i)d.attachments[i]={DimensionAttachmentKind::Line,view.measurement_geometry->curves[(i+int(reverse))%2].source,{},.5};
        require(automatic_dimension_kind(view,d.attachments[0],&d.attachments[1])==DrawingDimensionKind::Linear,
                "Imported nearly parallel plates became an angular dimension");
        const auto curves=projected_measurement_curves(view);
        const auto& first=*std::ranges::find(curves,d.attachments[0].reference,&ProjectedMeasurementCurve::source);
        const auto support=*measurement_line_support(first);
        const double dx=support.second.x-support.first.x,dy=support.second.y-support.first.y,n=std::hypot(dx,dy);
        const auto a=*resolve_dimension_attachment(view,d.attachments[0]),b=*resolve_dimension_attachment(view,d.attachments[1]);
        const double exact=std::abs((b.x-a.x)*(-dy/n)+(b.y-a.y)*(dx/n));
        const auto check=[&](const DrawingDimension& value) {
            const auto result=evaluate_drawing_dimension(view,value);
            require(result.state==MeasurementState::Resolved&&result.presentations.size()==1,"Imported plate linear dimension is unresolved");
            require(result.presentations[0].kind==kernel::ViewerDimensionKind::Linear&&std::abs(result.presentations[0].value-exact)<1e-10,
                    "Linear plate classification rounded the measured geometry");
        };
        check(d);
        MeasurementPickRequest request;request.mode=int(DimensionAttachmentKind::Line);request.parallel_line=d.attachments[0].reference;
        const auto picked=measurement_candidates(view,b,.01,request);
        require(std::ranges::any_of(picked,[&](const auto& item){return item.attachment.reference==d.attachments[1].reference;}),
                "Linear picker rejects the imported second plate");
        for(const Point2 delta:{Point2{3,-7},Point2{-9,12}}){drag_drawing_dimension(view,d,0,0,delta);check(d);}
        check(deserialize_drawing_dimensions(serialize_drawing_dimensions({d})).front());
        auto angular=d;angular.kind=DrawingDimensionKind::Angular;
        const auto result=evaluate_drawing_dimension(view,angular);
        require(result.state==MeasurementState::Resolved&&result.presentations.front().kind==kernel::ViewerDimensionKind::Angular,
                "Explicit tiny angular dimension was suppressed");
        const auto deg=result.presentations.front().value;
        require(std::abs(std::min(deg,180-deg)-0.0001365216917)<1e-9,"Explicit tiny angle lost precision");
        require(*view.measurement_geometry==*original.measurement_geometry,"Dimension modified its source coordinates");
        ++cases;
    }
    for(int decimals:{0,2,3,6,12})for(double slope:{0.,1e-9,1e-6,5e-6,1e-5,1e-4}) {
        auto v=original;auto geometry=*v.measurement_geometry;
        auto& line=geometry.curves.front();line.points={{-482,-10,0},{-449,-10+33*slope,0}};
        v.measurement_geometry=share_measurement_geometry(std::move(geometry));
        DimensionAttachment a{DimensionAttachmentKind::Line,v.measurement_geometry->curves[0].source,{},.5};
        DimensionAttachment b{DimensionAttachmentKind::Line,v.measurement_geometry->curves[1].source,{},.5};
        const auto expected=std::atan(std::abs(slope))*180/std::numbers::pi<std::pow(10.,-decimals)?DrawingDimensionKind::Linear:DrawingDimensionKind::Angular;
        require(automatic_dimension_kind(v,a,&b,decimals)==expected,
                "Parallel classification tolerance accepted a genuine angle");
        if(slope<1e-7) {
            auto legacy=make_drawing_dimension(v.id);legacy.attachments={a,b};legacy.style.decimals=decimals;
            require(evaluate_drawing_dimension(v,legacy).state==MeasurementState::Resolved,
                    "Text precision invalidated a previously supported explicit linear dimension");
        }
    }
    std::cout<<"Imported plate dimension: "<<cases<<" exact linear pairs, both orders, three rotations, scales, drags and tiny-angle controls passed\n";
}
void benchmark(const char* path) {
    const auto document=DrawingDocument::load(path);
    double total_before=0,total_after=0,total_preparation=0;std::size_t count=0;
    for(const auto& sheet:document.sheets)for(const auto& view:sheet.views) {
        if(view.output_source) {
            auto mesh=drawing_profile_mesh(*view.output_source,view.camera);
            auto actual=detail::project_drawing_edges(mesh,view.camera,true,false,true);
            std::erase_if(mesh.original_references.edges,[](const auto& edge){return edge.reference.semantic_key.starts_with(detail::cylinder_diameter_prefix);});
            const auto previous=detail::project_drawing_edges(mesh,view.camera,true,false,true);
            for(auto& edge:actual)if(edge.source.semantic_key.starts_with(detail::cylinder_diameter_prefix))edge.source={};
            require(actual==previous,"Cylinder measurement references changed displayed strokes, visibility or depth");
        }
        MeasurementPicker picker;std::vector<Point2> probes;
        const auto stride=std::max(std::size_t{1},(view.projected_edges.size()+23)/24);
        for(std::size_t i=0;i<view.projected_edges.size();i+=stride) {
            const auto& edge=view.projected_edges[i];
            if(!edge.points.empty())probes.push_back(edge.points[edge.points.size()/2]);
        }
        // Eight screen pixels at three pixels per paper millimetre.
        const double tolerance=8/(3*view.scale);
        const auto clock=[] {return std::chrono::steady_clock::now();};
        const auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
        if(probes.empty())continue;
        auto start=clock();picker.prepare(view);total_preparation+=ms(start,clock());
        for(auto p:probes)compare(picker,view,p,tolerance,{});
        for(int mode=0;mode<=int(DimensionAttachmentKind::Intersection);++mode) {
            MeasurementPickRequest request;request.mode=mode;
            for(std::size_t i=0;i<std::min(std::size_t{4},probes.size());++i)compare(picker,view,probes[i],tolerance,request);
        }
        start=clock();for(auto p:probes)measurement_candidates(view,p,tolerance,{});const auto before=ms(start,clock());
        start=clock();for(auto p:probes)picker.candidates(view,p,tolerance,{});const auto after=ms(start,clock());
        total_before+=before;total_after+=after;count+=probes.size();
        std::cout<<view.name<<": baseline="<<before/probes.size()<<" ms, prepared="<<after/probes.size()<<" ms per hover; tolerance="<<tolerance<<" model mm\n";
    }
    require(count>0,"Benchmark has no geometry");
    std::cout<<"Preparation="<<total_preparation<<" ms; "<<count<<" identical hover queries, speedup="<<total_before/total_after<<"x\n";
}
}
int main(int argc,char** argv) {
    try {verify_imported_plate_dimension();verify_tangent_arc_outline();verify();verify_ancestry_and_axis_crosses();verify_visible_straight_supports();if(argc==2)benchmark(argv[1]);std::cout<<"Measurement picker equivalence and invalidation passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
