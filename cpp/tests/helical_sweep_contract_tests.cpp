#include <chrono>
#include "profile_solid_fixture.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/helical_geometry.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <iostream>
#include <numbers>
#include <filesystem>
#include <set>
using namespace zima;
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static document::HistoryContainer fixture(double end_radius=10,bool rectangle=false){
    auto c=document::PartDocument::create_helical_sweep_container();
    auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
    base.plane=sketcher::SketchPlane::XY;base.refresh_default_frame();
    c.helical.circle_id=base.add_circle(0,0,10);c.helical.start_point_id=base.add_point(10,0);
    c.helical.sketches[0]=base.serialized();
    auto law=sketcher::Sketch::from_serialized(c.helical.sketches[1]);
    static_cast<void>(law.add_segment(0,0,end_radius-10,12.5));c.helical.sketches[1]=law.serialized();
    auto section=sketcher::Sketch::from_serialized(c.helical.sketches[2]);
    if(rectangle){for(auto a:std::vector<std::array<double,4>>{{-.5,-.3,.5,-.3},{.5,-.3,.5,.3},{.5,.3,-.5,.3},{-.5,.3,-.5,-.3}})static_cast<void>(section.add_segment(a[0],a[1],a[2],a[3]));}
    else static_cast<void>(section.add_circle(0,0,.5));
    c.helical.sketches[2]=section.serialized();return c;
}
static void verify_flat_spiral(){
    using namespace document::helical_geometry;
    for(bool left:{false,true})for(bool ends:{false,true}) {
        auto c=fixture();c.helical.left_handed=left;c.helical.pitch=2;
        c.helical.spiral=document::FlatSpiralParameters{3.25,ends?4.:0.,ends?6.:0.,1.5};
        document::PartDocument::reframe_helical_sketches(c);
        const auto p=path(c);
        const auto index=ends?2u:0u;
        require(p.count()==(ends?5:1),"Incorrect number of spiral segments");
        for(double u:{0.,.125,.25,.5,.75,1.}) {
            const double a=(left?-1:1)*6.5*std::numbers::pi*u,r=10+6.5*u;
            const auto v=p.at(index,u);
            require(std::hypot(v.x-r*std::cos(a),v.y-r*std::sin(a),v.z)<1e-10,"Incorrect spiral polar equation");
        }
        for(std::size_t i=1;i<p.count();++i) {
            require(norm(sub(p.at(i-1,1),p.at(i,0)))<1e-10,"Disconnected spiral end");
            require(norm(sub(unit(p.derivative(i-1,1)),unit(p.derivative(i,0))))<1e-10,"Non-tangent spiral end");
        }
        const auto request=document::PartDocument::helical_sweep_request(c);
        c.helical.curve_only=true;
        const auto wire=document::PartDocument::helical_curve_geometry(c);
        require(wire.edges.size()==p.count()&&norm(sub(wire.edges.front().points.front(),request.path_points.front()))<1e-8&&
                norm(sub(wire.edges.back().points.back(),request.path_points.back()))<1e-8,"Flat curve and sweep disagree");
    }
}
static void verify_redrawn_guide_frames(){
    using namespace document::helical_geometry;
    for(const auto plane:{sketcher::SketchPlane::XY,sketcher::SketchPlane::XZ,sketcher::SketchPlane::YZ})
    for(bool left:{false,true})for(double height:{12.5,-12.5}) {
        auto c=fixture();c.helical.left_handed=left;
        c.placement.x=12;c.placement.y=-3;c.placement.z=8;c.placement.rotation_y=25;c.placement.absolute_rotation_y=25;
        auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
        base.plane=plane;base.plane_offset=-3;base.circles.front().radius=83.191;
        for(auto& point:base.points)if(point.id==c.helical.start_point_id)point.x=83.191;
        c.helical.sketches[0]=base.serialized();
        for(double pitch:{5.,7.,4.}) {
            c.helical.pitch=pitch;
            auto guide=sketcher::Sketch::from_serialized(c.helical.sketches[1]);
            const auto removed=c.helical.guide_start_point_id;
            guide.remove_geometry(guide.segments.front().id);
            require(!guide.find_point(removed),"Redraw fixture retained the deleted guide endpoint");
            const auto line=guide.add_segment(0,0,1,height);
            const auto new_start=guide.segments.front().first_point_id;
            auto unresolved=c;unresolved.helical.sketches[1]=guide.serialized();
            bool rejected=false;try{document::PartDocument::reframe_helical_sketches(unresolved);}catch(const std::exception&){rejected=true;}
            require(rejected,"Evaluation silently rebound a missing guide reference");
            const auto authored=guide.serialized();accept_guide_sketch(c,guide);
            require(c.helical.guide_start_point_id==new_start&&c.helical.sketches[1]==authored,
                "Guide edit did not adopt the new native endpoint without changing authored geometry");
            document::PartDocument::reframe_helical_sketches(c);
            base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
            const auto section=sketcher::Sketch::from_serialized(c.helical.sketches[2]);
            const auto start=base.world_point(83.191,0);
            const auto radial=unit(sub(start,base.world_point(0,0)));
            const auto tangent=unit(add(radial,add(mul(base.resolved_normal,height),
                mul(cross(base.resolved_normal,radial),(left?-1.:1.)*2*std::numbers::pi*83.191*height/pitch))));
            require(norm(sub(section.resolved_origin,start))<1e-8&&dot(section.resolved_normal,tangent)>1-1e-8,
                "Redrawn guide placed the section away from the path start or tangent");
            require(std::abs(dot(section.resolved_x_axis,tangent))<1e-9&&
                std::abs(dot(section.resolved_y_axis,tangent))<1e-9,"Section axes are not in its tangent-normal plane");
            const auto valid_frame=c.helical.sketches[2];
            auto incomplete=guide;incomplete.remove_geometry(line);accept_guide_sketch(c,incomplete);
            try{document::PartDocument::reframe_helical_sketches(c);}catch(const std::exception&){}
            require(c.helical.sketches[2]==valid_frame,"Missing guide reset the last valid section frame");
            accept_guide_sketch(c,guide);document::PartDocument::reframe_helical_sketches(c);
            require(c.helical.sketches[2]==valid_frame,"Repair changed the valid section frame");
            auto part=document::PartDocument::create_default();part.history={c};
            const auto file=std::filesystem::temp_directory_path()/("zima-helical-redraw-"+part.document_id+".prtz");
            part.save(file);const auto reopened=document::PartDocument::load(file);std::filesystem::remove(file);
            require(reopened.history.front().helical.guide_start_point_id==new_start&&
                reopened.history.front().helical.sketches[2]==valid_frame,"Native reopen lost the adopted guide or section frame");
        }
    }
    std::cout<<"Helical redrawn-guide frame matrix passed (36 edits, all base planes, winding/height signs, native reopen)\n";
}
#include "helical_contour_contract.hpp"
int main(int argc,char** argv){try{
    if(argc==2&&(std::string_view(argv[1])=="--contours-only"||std::string_view(argv[1])=="--contour-equations-only")) {
        verify_contour_edit_matrix();verify_generalized_contours(std::string_view(argv[1])=="--contours-only");return 0;
    }
    verify_flat_spiral();
    verify_redrawn_guide_frames();
    if((argc==4||argc==5)&&std::string_view(argv[1])=="--benchmark-native") {
        require(!std::filesystem::exists(std::filesystem::u8path(argv[3])),"Benchmark output must be a new file");
        std::vector<kernel::BodyResult> previous;
        auto doc=document::PartDocument::load(std::filesystem::u8path(argv[2]),&previous);
        if(argc==5) {
            require(std::string_view(argv[4])=="helical-only","Unknown benchmark mode");
            std::vector<std::string> removed;
            for(const auto& c:doc.history)if(c.feature_kind!=document::FeatureKind::HelicalSweep)removed.push_back(c.id);
            for(const auto& id:removed)doc.erase_history_object(id);
            require(doc.history.size()==1,"Benchmark requires exactly one Helical Sweep");
        }
        const auto start=std::chrono::steady_clock::now();
        const auto operations=doc.kernel_operations();
        const auto prepared=std::chrono::steady_clock::now();
        kernel::OcctKernel measured;auto bodies=measured.evaluate_history(operations);
        const auto done=std::chrono::steady_clock::now();
        require(!bodies.empty()&&bodies.back().has_solid(),"Native Helical model did not regenerate a solid");
        measured.ensure_body_properties(bodies.back());
        if(argc==4&&!previous.empty()) {
            measured.ensure_body_properties(previous.back());
            require(std::abs(bodies.back().volume-previous.back().volume)<std::max(1e-5,std::abs(previous.back().volume)*1e-6),
                "Native model volume changed during Helical regeneration");
        }
        std::cout<<"prepare_ms="<<std::chrono::duration<double,std::milli>(prepared-start).count()
            <<" kernel_ms="<<std::chrono::duration<double,std::milli>(done-prepared).count()<<std::endl;
        std::cout<<"volume="<<bodies.back().volume<<" native-cache comparison passed\n";
        doc.save(std::filesystem::u8path(argv[3]),bodies);
        const auto reopened=document::PartDocument::load(std::filesystem::u8path(argv[3]));
        require(reopened.history==doc.history,"Native model history changed on reopening");return 0;
    }
    kernel::OcctKernel k;
    {
        auto empty=document::PartDocument::create_helical_sweep_container();
        require(sketcher::Sketch::from_serialized(empty.helical.sketches[0]).plane==sketcher::SketchPlane::XY,
            "New Helical base Sketch does not default to XY");
        const auto early=document::PartDocument::helical_axis_geometry(empty,true);
        require(early.axes.size()==1&&early.points.size()==2,"Incomplete Helical creation hides rotation axis");
        for(double height:{12.5,-12.5}) {
            auto c=fixture();c.placement.x=12;c.placement.y=-3;c.placement.rotation_y=25;
            auto base=sketcher::Sketch::from_serialized(c.helical.sketches[0]);
            base.plane_offset=-3;c.helical.sketches[0]=base.serialized();
            auto guide=sketcher::Sketch::from_serialized(c.helical.sketches[1]);
            for(auto& point:guide.points)if(point.id!=c.helical.guide_start_point_id)point.y=height;
            c.helical.sketches[1]=guide.serialized();
            document::PartDocument::reframe_helical_sketches(c,0);
            const auto path=document::helical_geometry::path(c,false);
            const auto axis=document::PartDocument::helical_axis_geometry(c);
            require(axis.axes.size()==1&&axis.points.size()==2,"Helical axis endpoints missing");
            require(document::helical_geometry::norm(document::helical_geometry::sub(axis.points[0].position,path.origin))<1e-9,"Axis base ignored placement/offset");
            const auto expected=document::helical_geometry::add(path.origin,document::helical_geometry::mul(path.axis,height));
            require(document::helical_geometry::norm(document::helical_geometry::sub(axis.points[1].position,expected))<1e-9,"Axis end ignored signed height");
            const auto request=document::PartDocument::helical_sweep_request(c);
            require(request.rotation_axis.has_value(),"Rotation axis did not reach calculation");
            const auto wires=document::PartDocument::helical_sketch_edges(c);
            require(!wires.empty()&&std::ranges::none_of(wires,[](const auto& e){return e.overlay;}),"Passive Sketch context excluded from 3D wire rendering");
        }
    }
    for(bool left:{false,true})for(bool open:{false,true})for(auto side:{document::ThinMode::Symmetric,document::ThinMode::OneSide,document::ThinMode::OtherSide})for(auto mode:{document::ProfileResultType::Surface,document::ProfileResultType::Thin}) {
        if(mode==document::ProfileResultType::Surface&&side!=document::ThinMode::Symmetric)continue;
        auto c=fixture();c.helical.result_type=mode;c.helical.thickness=.1;
        c.helical.left_handed=left;c.helical.thin_mode=side;
        c.sweep_precision.custom_tolerance=.001;
        auto profile=sketcher::Sketch::from_serialized(c.helical.sketches[2]);
        if(open) {
            profile.circles.clear();profile.points.clear();
            static_cast<void>(profile.add_segment(-.5,0,.5,0));c.helical.sketches[2]=profile.serialized();
        }
        auto doc=document::PartDocument::create_default();doc.history={c};
        const auto body=k.evaluate_history(doc.kernel_operations()).back();
        const auto& refs=body.mesh.original_references;
        require(std::ranges::count_if(body.mesh.axes,[](const auto& a){return a.reference.semantic_key.starts_with("helical:rotation-axis:");})==1,"Helical rotation axis absent from visible result");
        require(std::ranges::count_if(body.mesh.points,[](const auto& p){return p.reference.semantic_key.starts_with("helical:axis-point:");})==2,"Helical axis endpoints absent from visible result");
        require(std::ranges::count_if(refs.axes,[](const auto& a){return a.reference.semantic_key.starts_with("helical:rotation-axis:");})==1,"Calculated Helical axis missing");
        require(std::ranges::count_if(refs.points,[](const auto& p){return p.reference.semantic_key.starts_with("helical:axis-point:");})==2,"Calculated Helical axis endpoints missing");
        require(!body.mesh.triangles.empty(),"New Helical result has no geometry");
        if(mode==document::ProfileResultType::Surface) {
            require(std::abs(body.volume)<1e-8&&body.surface_area>100,"Helical Surface properties incorrect");
            for(const auto& face:body.mesh.original_references.triangle_references)
                require(face.surface_result&&!face.semantic_key.starts_with("start:from:")&&!face.semantic_key.starts_with("end:from:"),"Helical Surface cap or flag incorrect");
            if(open)for(const auto& point:profile.points) {
                require(std::ranges::any_of(body.mesh.original_references.edges,[&](const auto& e){return e.reference.semantic_key=="generated:"+point.id;}),"Helical open endpoint rail missing");
                for(const auto* role:{"start:generated:","end:generated:"})
                    require(std::ranges::any_of(body.mesh.original_references.points,[&](const auto& p){return p.reference.semantic_key==role+point.id;}),"Helical open endpoint missing");
            }
        } else {
            const double length=std::hypot(50*std::numbers::pi,12.5);
            const double outer=side==document::ThinMode::OneSide?.5:side==document::ThinMode::OtherSide?.6:.55;
            const double area=open?.1:std::numbers::pi*(outer*outer-(outer-.1)*(outer-.1));
            require(std::abs(body.volume-length*area)<length*area*.003,"Thin Helical volume differs from section area times path length");
        }
        const auto file=std::filesystem::temp_directory_path()/("zima-helical-result-mode-"+doc.document_id+".prtz");
        auto persisted=body;
        std::erase_if(persisted.mesh.axes,[](const auto& a){return a.reference.semantic_key.starts_with("helical:rotation-axis:");});
        std::erase_if(persisted.mesh.points,[](const auto& p){return p.reference.semantic_key.starts_with("helical:axis-point:");});
        doc.save(file,{persisted});std::vector<kernel::BodyResult> restored;
        auto loaded=document::PartDocument::load(file,&restored);std::filesystem::remove(file);
        require(std::ranges::count_if(restored.back().mesh.axes,[](const auto& a){return a.reference.semantic_key.starts_with("helical:rotation-axis:");})==1,"Persisted axis not displayed without recalculation");
        require(std::ranges::count_if(restored.back().mesh.points,[](const auto& p){return p.always_visible&&p.display_owner_id==p.reference.owner_id&&p.reference.semantic_key.starts_with("helical:axis-point:");})==2,"Persisted axis endpoints not displayed without recalculation");
        require(std::ranges::any_of(restored.back().mesh.original_references.axes,[](const auto& a){return a.reference.semantic_key.starts_with("helical:rotation-axis:");}),"Rotation axis not persisted");
        for(const auto& point:refs.points)if(point.reference.semantic_key.starts_with("helical:axis-point:")) {
            document::Placement attachment;attachment.references={{{},c.id,point.reference.semantic_key}};
            require(document::resolve_placement(attachment,restored.back().mesh.original_references),"Axis endpoint cannot be referenced after reopen");
        }
        require(loaded.history.front().helical.result_type==mode&&loaded.history.front().helical.thickness==.1&&loaded.history.front().helical.thin_mode==side&&loaded.history.front().helical.left_handed==left,"Helical result parameters not persisted");
    }
    {
        auto c=fixture();c.helical.result_type=document::ProfileResultType::Surface;c.sweep_precision.custom_tolerance=.001;
        auto profile=sketcher::Sketch::from_serialized(c.helical.sketches[2]);
        static_cast<void>(profile.add_circle(0,0,.25));c.helical.sketches[2]=profile.serialized();
        auto doc=document::PartDocument::create_default();doc.history={c};
        const auto body=k.evaluate_history(doc.kernel_operations()).back();
        const double area=1.5*std::numbers::pi*std::hypot(50*std::numbers::pi,12.5);
        require(std::abs(body.surface_area-area)<area*.003&&std::abs(body.volume)<1e-8,"Helical Surface inner contour lost or capped");
    }
    if(argc==2&&std::string_view(argv[1])=="--result-modes-only") {
        std::cout<<"Helical result modes: open/closed Surface, all Thin sides, both winding directions, ancestry and native persistence passed\n";
        return 0;
    }
    {
        auto doc=document::PartDocument::create_default();doc.history={fixture()};
        doc.history.front().sweep_precision.custom_tolerance=.01;
        const auto coarse=doc.kernel_operations();
        doc.history.front().sweep_precision.custom_tolerance=.00001;
        const auto fine=doc.kernel_operations();
        const auto& a=std::get<kernel::Sweep3DRequest>(coarse.front().primitive);
        const auto& b=std::get<kernel::Sweep3DRequest>(fine.front().primitive);
        require(a.linear_tolerance==0.01&&b.linear_tolerance==0.00001,
            "Feature tolerance did not reach sweep request");
        require(b.path_segments.size()>a.path_segments.size(),
            "Sweep approximation ignored feature precision");
        require(kernel::history_fingerprint(coarse,1)!=kernel::history_fingerprint(fine,1),
            "Precision change reused a stale body fingerprint");
        auto cylinder=zima::test::circular_feature(doc,40,50);doc.history={cylinder};
        doc.document_precision["mesh_deflection"]="0.1";
        const auto rough=k.evaluate_history(doc.kernel_operations());
        doc.document_precision["mesh_deflection"]="0.001";
        const auto smooth=k.evaluate_history_incremental(doc.kernel_operations(),rough);
        const auto point_count=[](const auto& body){std::size_t count=0;for(const auto& edge:body.mesh.edges)count+=edge.points.size();return count;};
        require(point_count(smooth.back())>point_count(rough.back()),
            "Edge sampling ignored mesh deviation or reused coarse cache");
        require(smooth.back().mesh.triangles.size()>rough.back().mesh.triangles.size(),
            "Surface tessellation ignored mesh deviation");
        require(std::abs(smooth.back().volume-rough.back().volume)<1e-8,
            "Display precision changed body geometry");
    }

    for(bool left:{false,true})for(bool rectangle:{false,true}){
        auto c=fixture(10,rectangle);c.helical.left_handed=left;
        auto p=document::helical_geometry::path(c);
        require(std::abs(p.at(0,1).x+10)<1e-7&&std::abs(p.at(0,1).z-12.5)<1e-7,"Partial-turn endpoint incorrect");
        auto doc=document::PartDocument::create_default();doc.history={c};
        const auto result=k.evaluate_history(doc.kernel_operations());
        const auto guide=sketcher::Sketch::from_serialized(c.helical.sketches[1]);
        const auto key="centerline:from:"+guide.segments.front().id;
        const auto centerline=std::ranges::find_if(result.back().mesh.edges,[&](const auto& e){return e.reference.semantic_key==key;});
        require(centerline!=result.back().mesh.edges.end() && centerline->points.size()>20 && centerline->dash_dot,
            "Helical solid has no curved centerline");
        for (const bool start : {true,false}) {
            const auto endpoint_key=std::string("sweep:path-point:")+(start?"start:from:":"end:from:")+guide.segments.front().id;
            document::Placement attachment;attachment.references={{{},c.id,endpoint_key}};
            require(document::resolve_placement(attachment,result.back().mesh.original_references),
                "Helical endpoint cannot be used for placement");
            const auto expected=start?centerline->points.front():centerline->points.back();
            require(std::hypot(std::hypot(attachment.x-expected.x,attachment.y-expected.y),attachment.z-expected.z)<1e-7,
                "Helical endpoint has incorrect position");
        }
        require(std::ranges::count_if(result.back().mesh.edges,[&](const auto& e){return e.reference.semantic_key==key;})==1,
            "Helical approximation pieces leaked into centerline identity");
        require(std::ranges::none_of(result.back().mesh.original_references.axes,[&](const auto& a){return a.reference.semantic_key==key;}),
            "Helix centerline was incorrectly offered as a straight axis");
        for(const auto& point:centerline->points)require(std::abs(std::hypot(point.x,point.y)-10)<.002,
            "Helix centerline departed from its radius");

        if(!rectangle){
            const auto& reference_edges=result.back().mesh.original_references.edges;
            for(const auto& edge:reference_edges)if(edge.reference.semantic_key.starts_with("seam:generated:"))
                require(edge.edge_treatment_side_references.empty()&&edge.edge_treatment_side_directions.empty(),"Single-face seam acquired treatment sides");
            require(std::ranges::count_if(reference_edges,[](const auto& edge){
                return (edge.reference.semantic_key.starts_with("start:generated:")||edge.reference.semantic_key.starts_with("end:generated:"))&&
                    edge.edge_treatment_side_references.size()==2&&edge.edge_treatment_side_directions.size()==2&&
                    edge.edge_treatment_side_directions[0].size()==edge.points.size()&&edge.edge_treatment_side_directions[1].size()==edge.points.size();
            })==2,"Helical cap rims lost their two sampled treatment sides");
            require(std::ranges::any_of(result.back().mesh.original_references.edges,[](const auto& edge){return edge.reference.semantic_key.starts_with("seam:generated:")&&edge.points.size()>33;}),
                "Long helical wire still uses a fixed 33-point approximation");
        }
        std::set<std::string> caps;
        for(const auto& ref:result.back().mesh.original_references.triangle_references)
            if(ref.owner_id==c.id&&(ref.semantic_key.starts_with("start:from:")||ref.semantic_key.starts_with("end:from:"))){
                caps.insert(ref.semantic_key);
                const auto tangent=document::helical_geometry::unit(p.derivative(0,ref.semantic_key.starts_with("start:")?0:1));
                require(ref.surface&&std::abs(document::helical_geometry::dot(tangent,ref.surface->axis))>1-1e-6,"Cap is not normal to the endpoint tangent");
            }
        require(caps.size()==2,"Start/end caps lost their persisted profile-region parents");
        std::set<std::string> checked_faces;
        bool side_resolved=false;
        for(const auto& ref:result.back().mesh.original_references.triangle_references) {
            if(ref.owner_id!=c.id || !checked_faces.insert(ref.semantic_key).second)continue;
            document::Placement placement;placement.references={{{},ref.owner_id,ref.semantic_key}};
            const bool offered=document::resolve_placement(placement,result.back().mesh.original_references);
            if(caps.contains(ref.semantic_key))require(offered,"Helical endpoint cap rejected for placement");
            else {
                // General original surfaces have used persisted triangles for
                // placement since 2026-09-29; they are not analytic planes.
                require(offered,"Helical original side rejected by general-surface placement");side_resolved=true;
            }
        }
        require(side_resolved,"Helical placement test did not exercise a side face");
        if(!left&&!rectangle){
            const auto file=std::filesystem::temp_directory_path()/"zima-helical-contract.prtz";
            doc.save(file,result);std::vector<kernel::BodyResult> loaded_bodies;
            auto loaded=document::PartDocument::load(file,&loaded_bodies);
            require(loaded.history.back().feature_kind==document::FeatureKind::HelicalSweep,"Helical type not persisted");
            require(loaded.history.back().helical.start_point_id==c.helical.start_point_id,"Start Point identity not persisted");
            std::set<std::string> loaded_caps;
            for(const auto& ref:loaded_bodies.back().mesh.original_references.triangle_references)if(caps.contains(ref.semantic_key))loaded_caps.insert(ref.semantic_key);
            require(loaded_caps==caps,"Cap references changed after save/load");
            for (const auto& endpoint : result.back().mesh.points) {
                if (!endpoint.reference.semantic_key.starts_with("sweep:path-point:")&&!endpoint.reference.semantic_key.starts_with("helical:axis-point:")) continue;
                require(std::ranges::any_of(loaded_bodies.back().mesh.points,[&](const auto& p) {
                    return p.reference==endpoint.reference && p.always_visible && p.display_owner_id==c.id;
                }),"Helical endpoint marker/reference was lost on reopening");
            }
            auto changed=c;changed.helical.pitch=6;changed.helical.left_handed=true;
            auto guide=sketcher::Sketch::from_serialized(changed.helical.sketches[1]);
            for(auto& point:guide.points)if(point.id!=changed.helical.guide_start_point_id)point.y*=1.2;
            changed.helical.sketches[1]=guide.serialized();doc.history={changed};
            auto regenerated=k.evaluate_history(doc.kernel_operations());
            for (const auto& endpoint : result.back().mesh.points) {
                if (!endpoint.reference.semantic_key.starts_with("sweep:path-point:")&&!endpoint.reference.semantic_key.starts_with("helical:axis-point:")) continue;
                document::Placement attachment;
                attachment.references={{{},c.id,endpoint.reference.semantic_key}};
                require(document::resolve_placement(attachment,regenerated.back().mesh.original_references),
                    "Helical endpoint identity changed with pitch/guide dimensions");
            }
            std::set<std::string> new_caps;
            for(const auto& ref:regenerated.back().mesh.original_references.triangle_references)if(caps.contains(ref.semantic_key)){
                new_caps.insert(ref.semantic_key);require(ref.surface&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane,"Cap has no saved plane for downstream attachment");
                auto next=fixture();auto base=sketcher::Sketch::from_serialized(next.helical.sketches[0]);base.plane=sketcher::SketchPlane::XZ;next.helical.sketches[0]=base.serialized();document::ConstructionReference attachment{ref.instance_path,ref.owner_id,ref.semantic_key};attachment.orientation_drives_rotation=true;attachment.orientation_role="front";next.placement.references={attachment};
                require(document::resolve_placement(next.placement,regenerated.back().mesh.original_references),"Cap placement failed");document::PartDocument::reframe_helical_sketches(next,0);
                const auto plane=sketcher::Sketch::from_serialized(next.helical.sketches[0]);
                require(std::abs(document::helical_geometry::dot(plane.resolved_normal,ref.surface->axis))>1-1e-6,"FRONT placement did not orient the base Sketch");
                require(std::abs(document::helical_geometry::dot(document::helical_geometry::sub(plane.resolved_origin,ref.surface->origin),ref.surface->axis))<1e-5,"Downstream plane attachment lost changed cap");
            }
            require(new_caps==caps,"Pitch, height or handedness exchanged cap identities");
        }
        const double length=2.5*std::hypot(20*std::numbers::pi,5.);
        const double expected=length*(rectangle?.6:std::numbers::pi*.25);
        std::cout<<"volume "<<result.back().volume<<" expected "<<expected<<std::endl;
        require(std::abs(result.back().volume-expected)<expected*.002,"Helical solid volume mismatch");
    }
    auto c=fixture(7);auto p=document::helical_geometry::path(c);require(std::abs(p.at(0,1).x+7)<1e-7,"Cone radius lost");
    auto doc=document::PartDocument::create_default();doc.history={c};require(k.evaluate_history(doc.kernel_operations()).back().volume>0,"Conical sweep failed");
    auto reverse=fixture();auto reverse_law=sketcher::Sketch::from_serialized(reverse.helical.sketches[1]);
    for(auto& pt:reverse_law.points)pt.y=-pt.y;reverse.helical.sketches[1]=reverse_law.serialized();
    doc.history={reverse};require(k.evaluate_history(doc.kernel_operations()).back().volume>0,"Negative axial guide failed");
    auto subtract=fixture();subtract.combine_mode=document::CombineMode::Subtract;
    auto block=zima::test::rectangular_feature(doc,{40,40,40});
    doc.history={block,subtract};const auto subtraction=k.evaluate_history(doc.kernel_operations());
    require(subtraction.back().volume<subtraction.front().volume,"Helical subtract did not remove material");
    for(int shape:{0,1}){
        auto curved=fixture();auto law=sketcher::Sketch::create_default();law.owner_container_id=curved.id;
        curved.helical.guide_start_point_id=law.add_point(0,0);
        if(shape==0)static_cast<void>(law.add_arc(-5,0,0,0,-1,3));
        else static_cast<void>(law.add_bspline({{0,0},{1,3},{0,6},{2,8}}));
        curved.helical.sketches[1]=law.serialized();doc.history={curved};
        require(k.evaluate_history(doc.kernel_operations()).back().volume>0,"Curved radial law failed");
    }
    auto hollow=fixture();auto section=sketcher::Sketch::from_serialized(hollow.helical.sketches[2]);
    static_cast<void>(section.add_circle(0,0,.25));hollow.helical.sketches[2]=section.serialized();doc.history={hollow};
    const auto hollow_body=k.evaluate_history(doc.kernel_operations()).back();
    require(std::abs(hollow_body.volume-2.5*std::hypot(20*std::numbers::pi,5.)*std::numbers::pi*(.25-.0625))<.1,"Hollow section volume incorrect");
    for(int invalid:{0,1,2}){
        auto bad=fixture();auto law=sketcher::Sketch::from_serialized(bad.helical.sketches[1]);
        if(invalid==0)for(auto& point:law.points)point.y=0;
        if(invalid==1)static_cast<void>(law.add_segment(0,0,2,4));
        if(invalid==2)for(auto& point:law.points)if(point.y>0)point.x=-11;
        bad.helical.sketches[1]=law.serialized();bool rejected=false;
        try{static_cast<void>(document::PartDocument::helical_sweep_request(bad));}catch(const std::exception&){rejected=true;}
        require(rejected,"Invalid radial law was accepted");
    }
    auto crossing=fixture();crossing.helical.pitch=.5;
    auto short_law=sketcher::Sketch::from_serialized(crossing.helical.sketches[1]);for(auto& pt:short_law.points)pt.y*=.06;crossing.helical.sketches[1]=short_law.serialized();
    doc.history={crossing};
    const auto crossing_body=k.evaluate_history(doc.kernel_operations()).back();
    require(!crossing_body.kernel_shape.empty()&&!crossing_body.mesh.triangles.empty(),"Overlapping spring was not calculated");
    const auto crossing_file=std::filesystem::temp_directory_path()/"zima-helical-overlap.prtz";
    doc.save(crossing_file,{crossing_body});std::vector<kernel::BodyResult> crossing_restored;
    const auto crossing_loaded=document::PartDocument::load(crossing_file,&crossing_restored);
    std::filesystem::remove(crossing_file);
    require(crossing_restored.back().kernel_shape==crossing_body.kernel_shape&&
        crossing_restored.back().volume==crossing_body.volume,"Overlapping spring changed on native reopen");
    require(crossing_loaded.history.back().helical.pitch==.5,"Overlapping spring pitch was not preserved");
    std::cout<<"Helical Sweep contracts passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
