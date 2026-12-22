#include "profile_solid_fixture.hpp"
#include <zima/sketcher/equation_curve.hpp>
#include <zima/document/part_document.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/surface_results.hpp>
#include <zima/document/helical_geometry.hpp>
#include <zima/document/document_session.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <set>
#include <BRepBndLib.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Shape.hxx>
#include <sstream>
using namespace zima;
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void close(double actual,double expected,const char* message){
    if(std::abs(actual-expected)>std::max(.02,std::abs(expected)*.002)) {
        std::cerr<<message<<": "<<actual<<" expected "<<expected<<std::endl;throw std::runtime_error(message);
    }
}
static std::size_t profile_at(document::HistoryContainer& c,const document::Curve3DStation& station,double radius,bool open=false) {
    const auto i=document::PartDocument::ensure_sweep2d_profile(c,station.point_id,station.incoming);
    auto sketch=sketcher::Sketch::from_serialized(c.sweep2d.profiles[i].sketch_serialized);
    if(open)static_cast<void>(sketch.add_segment(-radius,0,radius,0));
    else static_cast<void>(sketch.add_circle(0,0,radius));
    c.sweep2d.profiles[i].sketch_serialized=sketch.serialized();return i;
}
static document::HistoryContainer fixture(bool arc=false,bool open=false){
    auto c=document::PartDocument::create_sweep2d_container();
    auto path=sketcher::Sketch::from_serialized(c.sweep2d.path_sketch);
    if(arc)static_cast<void>(path.add_arc(10,0,0,0,10,10,false,1e-6,true));
    else static_cast<void>(path.add_segment(0,0,0,20));
    c.sweep2d.path_sketch=path.serialized();document::PartDocument::reframe_sweep2d_sketches(c);
    profile_at(c,document::PartDocument::sweep2d_route(c).stations.front(),2,open);return c;
}
#include "sweep2d_free_path_contract.inc"
int main(int argc,char** argv){try{
    kernel::OcctKernel kernel;
    verify_free_planar_paths(kernel);
    if(argc==3&&std::string_view(argv[1])=="--surface") {
        auto native=document::PartDocument::load(std::filesystem::u8path(argv[2]));
        auto& sweep=native.history.back();require(sweep.feature_kind==document::FeatureKind::Sweep2D,"Fixture does not end in 2D Sweep");
        sweep.sweep2d.result_type=document::ProfileResultType::Surface;sweep.combine_mode=document::CombineMode::Add;
        const auto request=document::PartDocument::sweep2d_request(sweep);
        const auto isolated=kernel.evaluate_history({{sweep.id,request}}).back();
        for(const auto* faces:{&isolated.mesh.triangle_references,&isolated.mesh.original_references.triangle_references}) {
            std::map<std::string,std::size_t> owners;for(const auto& f:*faces)++owners[f.owner_id];
            std::cout<<"Isolated Sweep owners:"<<std::endl;for(const auto& [owner,count]:owners)std::cout<<owner<<": "<<count<<std::endl;
        }
        std::cout<<"Sweep segments="<<request.path_segments.size()<<" sections="<<request.sections.size()<<std::endl;
        for(const auto& s:request.sections)std::cout<<"section "<<s.point_index<<" curves="<<s.profile.outer_edge_source_ids.size()<<" points="<<s.profile.outer_vertex_source_ids.size()<<std::endl;
        const auto results=kernel.evaluate_history(native.kernel_operations());
        require(results.back().calculation_errors.empty(),"Actual Surface calculation failed");
        for(const auto* faces:{&results.back().mesh.triangle_references,&results.back().mesh.original_references.triangle_references}) {
            std::size_t found{},surface{};
            for(const auto& face:*faces)if(face.owner_id==sweep.id||face.owner_id==sweep.feature_id){++found;surface+=face.surface_result;}
            std::cout<<"Actual Sweep triangles="<<found<<" surface="<<surface<<std::endl;
            if(found!=surface||!found){std::map<std::string,std::size_t> owners;for(const auto& face:*faces)++owners[face.owner_id];for(const auto& [id,count]:owners)std::cout<<id<<": "<<count<<std::endl;}
            require(found>0&&found==surface,"Actual Surface lost its yellow style");
        }
        return 0;
    }
    for(bool open:{false,true}) {
        auto native=document::PartDocument::create_default();
        auto sweep=fixture(false,open);
        auto guide=sketcher::Sketch::from_serialized(sweep.sweep2d.path_sketch);
        static_cast<void>(guide.add_arc(10,20,0,20,10,30,false,1e-6,true));
        sweep.sweep2d.path_sketch=guide.serialized();
        document::PartDocument::reframe_sweep2d_sketches(sweep);
        sweep.sweep2d.result_type=document::ProfileResultType::Surface;
        native.history={sweep};
        const auto bodies=kernel.evaluate_history(native.kernel_operations());
        const auto check_surface=[&](const auto& body) {
            require(body.calculation_errors.empty(),"Line/arc Surface calculation failed");
            require(!body.mesh.triangle_references.empty(),"Line/arc Surface has no triangles");
            for(const auto* refs:{&body.mesh.triangle_references,&body.mesh.original_references.triangle_references})
                for(const auto& face:*refs)require(face.surface_result,"Line/arc Surface lost its yellow result style");
            auto hidden=body.mesh;kernel::hide_surface_results(hidden);
            require(hidden.triangles.empty(),"Hidden line/arc Surface retains gray triangles");
        };
        check_surface(bodies.back());
        const auto file=std::filesystem::temp_directory_path()/("zima-sweep-surface-"+sweep.id+".prtz");
        native.save(file,bodies);std::vector<kernel::BodyResult> restored;
        const auto loaded=document::PartDocument::load(file,&restored);std::filesystem::remove(file);
        require(loaded.history==native.history,"Surface save/reopen changed its definition");
        check_surface(restored.back());
    }
    // Direction is independent of the first native point and of the material
    // side of a closed Thin profile. Exercise actual geometry and persistence.
    for(bool circle:{false,true})for(auto type:{document::ProfileResultType::Solid,
            document::ProfileResultType::Surface,document::ProfileResultType::Thin})
        for(auto side:{document::ThinMode::OneSide,document::ThinMode::OtherSide,document::ThinMode::Symmetric}) {
        auto sweep=fixture();auto& profile=sweep.sweep2d.profiles.front();
        auto sketch=sketcher::Sketch::from_serialized(profile.sketch_serialized);
        if(circle) {
            const auto circle_id=sketch.circles.front().id;
            for(unsigned q=0;q<4;++q) {
                const auto p=sketch.add_point(2*std::cos(q*std::numbers::pi/2),2*std::sin(q*std::numbers::pi/2));
                static_cast<void>(sketch.add_point_reference_constraint(p,"sketch_keypoint:circle:"+circle_id+":"+std::to_string(q)));
            }
        } else {
            sketch=sketcher::Sketch::create_default();sketch.id=profile.sketch_id;
            static_cast<void>(sketch.add_rectangle(-2,-2,2,2));
        }
        profile.sketch_serialized=sketch.serialized();document::PartDocument::reframe_sweep2d_sketches(sweep);
        const auto mapping=document::sweep3d_profile_correspondence(sketch);
        profile.correspondence_start_point_id=mapping.point_ids[1];
        sweep.sweep2d.result_type=type;sweep.sweep2d.thickness=.25;sweep.sweep2d.thin_mode=side;
        auto native=document::PartDocument::create_default();native.history={sweep};
        const auto normal=kernel.evaluate_history(native.kernel_operations()).back();
        sweep.sweep2d.profiles.front().correspondence_reversed=true;native.history={sweep};
        const auto request=document::PartDocument::sweep2d_request(sweep);
        const auto& ids=request.sections.front().profile.outer_vertex_source_ids;
        require(ids==std::vector<std::string>{mapping.point_ids[1],mapping.point_ids[0],mapping.point_ids[3],mapping.point_ids[2]},
            "Reversed profile did not retain its first native point and adjacent traversal");
        const auto backwards=kernel.evaluate_history(native.kernel_operations());
        require(backwards.back().calculation_errors.empty(),"Reversing closed profile failed");
        close(backwards.back().volume,normal.volume,"Reversing a profile changed its material side/volume");
        close(backwards.back().surface_area,normal.surface_area,"Reversing a profile changed its surface area");
        if(type==document::ProfileResultType::Solid)close(backwards.back().volume,(circle?4*std::numbers::pi:16)*20,
            "Reversed solid has incorrect independent volume");
        if(type==document::ProfileResultType::Surface)
            for(const auto& ref:backwards.back().mesh.triangle_references)require(ref.surface_result&&ref.valid(),
                "Reversed surface lost its native identity/style");
        const auto file=std::filesystem::temp_directory_path()/("zima-direction-"+sweep.id+".prtz");
        native.save(file,backwards);std::vector<kernel::BodyResult> restored;
        const auto reopened=document::PartDocument::load(file,&restored);std::filesystem::remove(file);
        require(reopened.history==native.history&&reopened.history.front().sweep2d.profiles.front().correspondence_reversed,
            "Native reopen lost profile direction");
        close(restored.back().volume,backwards.back().volume,"Native reopen changed reversed geometry");
    }
    for(bool at_origin:{false,true})for(bool rotated:{false,true}) {
        auto c=document::PartDocument::create_sweep2d_container();
        auto guide=sketcher::Sketch::from_serialized(c.sweep2d.path_sketch);
        const double x=at_origin?0:7,y=at_origin?0:11;
        static_cast<void>(guide.add_segment(x,y,x,y+20));
        static_cast<void>(guide.add_arc(x+10,y+20,x,y+20,x+20,y+20,false,1e-6,true));
        static_cast<void>(guide.add_segment(x+20,y+20,x+20,y));
        static_cast<void>(guide.add_arc(x+10,y,x+20,y,x,y,false,1e-6,true));
        c.sweep2d.path_sketch=guide.serialized();
        if(rotated){c.placement.rotation_x=25;c.placement.rotation_y=35;c.placement.rotation_z=15;}
        c.sweep2d.path_plane=document::ConstructionReference{{},c.container_origin.id,"origin:plane:xy"};
        document::PartDocument::resolve_sweep2d_planes(c,{});
        const auto route=document::PartDocument::sweep2d_route(c);
        require(route.segments.size()==4 && route.stations.front().point_id==route.stations.back().point_id,
            "Closed capsule did not retain its native seam point");
        profile_at(c,route.stations.front(),1);
        auto native=document::PartDocument::create_default();native.history={c};
        const auto body=kernel.evaluate_history(native.kernel_operations()).back();
        close(body.volume,(40+20*std::numbers::pi)*std::numbers::pi,"Closed capsule sweep volume");
        require(body.calculation_errors.empty(),"Closed capsule sweep has a calculation error");
        auto reversed=c;
        for(unsigned flip=0;flip<4;++flip) {
            document::PartDocument::reverse_sweep2d_path(reversed);native.history={reversed};
            const auto reversed_route=document::PartDocument::sweep2d_route(reversed);
            require(reversed_route.stations.front().point_id==route.stations.front().point_id,
                "Reversing a closed path moved its seam");
            const auto checked=kernel.evaluate_history(native.kernel_operations()).back();
            require(checked.calculation_errors.empty()&&std::abs(checked.volume-body.volume)<1e-6&&
                std::abs(checked.surface_area-body.surface_area)<1e-6,"Reversed closed path changed material geometry");
        }
        for(const auto mode:{document::ThinMode::OneSide,document::ThinMode::OtherSide,document::ThinMode::Symmetric}) {
            auto thin=c;thin.sweep2d.result_type=document::ProfileResultType::Thin;
            thin.sweep2d.thickness=.2;thin.sweep2d.thin_mode=mode;native.history={thin};
            const double area=std::numbers::pi*(mode==document::ThinMode::OneSide?.36:
                mode==document::ThinMode::OtherSide?.44:.4);
            close(kernel.evaluate_history(native.kernel_operations()).back().volume,
                (40+20*std::numbers::pi)*area,"Closed Thin Sweep volume");
        }
        for(bool open:{false,true}) {
            auto surface=c;surface.sweep2d.result_type=document::ProfileResultType::Surface;
            if(open) {
                auto sketch=sketcher::Sketch::from_serialized(surface.sweep2d.profiles.front().sketch_serialized);
                sketch.circles.clear();sketch.points.clear();
                static_cast<void>(sketch.add_segment(-1,0,1,0));
                surface.sweep2d.profiles.front().sketch_serialized=sketch.serialized();
            }
            native.history={surface};const auto sheet=kernel.evaluate_history(native.kernel_operations()).back();
            close(sheet.volume,0,"Closed Surface Sweep acquired volume");
            close(sheet.surface_area,(40+20*std::numbers::pi)*(open?2:2*std::numbers::pi),
                "Closed Surface Sweep area");
            require(std::ranges::none_of(sheet.mesh.original_references.triangle_references,
                [](const auto& face){return face.semantic_key.starts_with("sweep:cap:");}),
                "Closed Surface Sweep exposed a cap");
        }
        native.history={c};
        const auto file=std::filesystem::temp_directory_path()/("zima-closed-sweep-"+c.id+".prtz");
        native.save(file,{body});std::vector<kernel::BodyResult> saved;
        const auto loaded=document::PartDocument::load(file,&saved);std::filesystem::remove(file);
        require(loaded.history==native.history && saved.back().volume==body.volume &&
            saved.back().mesh.original_references.triangle_references==body.mesh.original_references.triangle_references,
            "Closed Sweep lost its definition or ancestry on reopening");
    }
    // A U-shaped route reaches a tangent opposite to its first tangent.
    // The actual KAPSA Sketch supplies a closed lower-face radius lead-in.
    for(bool into_stock:{false,true}) {
        std::ifstream input(std::filesystem::path(__FILE__).parent_path()/"fixtures/sketch/capsule-line-distance.json");
        auto outline=sketcher::Sketch::from_serialized(std::string(std::istreambuf_iterator<char>(input),{}));
        auto native=document::PartDocument::create_default();
        auto stock=document::PartDocument::create_extrusion_container(outline.id);
        stock.extrusion.length_forward=10;outline.owner_container_id=stock.id;
        native.sketches.push_back(outline);
        auto cut=document::PartDocument::create_sweep2d_container();
        auto guide=outline;guide.owner_container_id=cut.id;guide.id+="-closed-path";
        cut.sweep2d.path_sketch=guide.serialized();
        document::PartDocument::reframe_sweep2d_sketches(cut);
        const auto curves=document::helical_geometry::guide_curves(guide,{0.,0.},true,true);
        double signed_area=0;
        for(const auto& curve:curves)for(unsigned i=0;i<128;++i) {
            const auto a=curve.at(double(i)/128),b=curve.at(double(i+1)/128);
            signed_area+=a[0]*b[1]-a[1]*b[0];
        }
        const double x=signed_area>0?3:-3,y=into_stock?3:-3;
        const auto station=document::PartDocument::sweep2d_route(cut).stations.front();
        const auto index=document::PartDocument::ensure_sweep2d_profile(cut,station.point_id,station.incoming);
        auto profile=sketcher::Sketch::from_serialized(cut.sweep2d.profiles[index].sketch_serialized);
        static_cast<void>(profile.add_segment(0,0,x,0));
        static_cast<void>(profile.add_arc(0,0,x,0,0,y,false,1e-6,x*y<0));
        static_cast<void>(profile.add_segment(0,y,0,0));
        cut.sweep2d.profiles[index].sketch_serialized=profile.serialized();cut.combine_mode=document::CombineMode::Subtract;
        native.history={stock,cut};
        const auto bodies=kernel.evaluate_history(native.kernel_operations());
        const double length=200+2*std::numbers::pi*outline.arcs.front().radius;
        const double removed=9*std::numbers::pi*length/4-18*std::numbers::pi;
        close(bodies.back().volume,bodies.front().volume-(into_stock?removed:0),
            "Closed KAPSA radius lead-in cut volume or authored side");
        for(unsigned flip=0;flip<4;++flip) {
            document::PartDocument::reverse_sweep2d_path(cut);native.history={stock,cut};
            const auto reversed=kernel.evaluate_history(native.kernel_operations()).back();
            require(reversed.calculation_errors.empty(),"Reversed KAPSA radius lead-in failed");
            close(reversed.volume,bodies.back().volume,"Reversed KAPSA radius lead-in changed material side");
            close(reversed.surface_area,bodies.back().surface_area,"Reversed KAPSA radius lead-in changed area");
        }
    }
    // An offset quarter-circle must retain its planar side at that half-turn.
    for(bool outside:{false,true})for(bool rotated:{false,true}) {
        auto native=document::PartDocument::create_default();
        auto stock=sketcher::Sketch::create_default();
        static_cast<void>(stock.add_rectangle(-50,-20,50,0));
        static_cast<void>(stock.add_corner_fillet(stock.segments[0].id,stock.segments[3].id,12));
        static_cast<void>(stock.add_corner_fillet(stock.segments[0].id,stock.segments[1].id,12));
        auto base=document::PartDocument::create_extrusion_container(stock.id);
        base.extrusion.length_forward=10;stock.owner_container_id=base.id;
        native.sketches.push_back(stock);
        auto cut=document::PartDocument::create_sweep2d_container();
        auto path=sketcher::Sketch::from_serialized(cut.sweep2d.path_sketch);
        static_cast<void>(path.add_segment(0,0,0,-8));
        static_cast<void>(path.add_arc(12,-8,0,-8,12,-20));
        static_cast<void>(path.add_segment(12,-20,88,-20));
        static_cast<void>(path.add_arc(88,-8,88,-20,100,-8));
        static_cast<void>(path.add_segment(100,-8,100,0));
        cut.sweep2d.path_sketch=path.serialized();cut.placement.x=-50;cut.placement.z=10;
        if(rotated){cut.placement.rotation_x=25;cut.placement.rotation_y=35;cut.placement.rotation_z=15;}
        cut.sweep2d.path_plane=document::ConstructionReference{{},cut.container_origin.id,"origin:plane:xy"};
        document::PartDocument::resolve_sweep2d_planes(cut,{});
        const auto route=document::PartDocument::sweep2d_route(cut);
        const auto index=document::PartDocument::ensure_sweep2d_profile(cut,route.stations.front().point_id,false);
        auto profile=sketcher::Sketch::from_serialized(cut.sweep2d.profiles[index].sketch_serialized);
        const double height=outside?10:-10;
        static_cast<void>(profile.add_segment(10,0,0,0));
        static_cast<void>(profile.add_segment(0,height,0,0));
        static_cast<void>(profile.add_arc(0,0,0,height,10,0,false,1e-6,outside));
        cut.sweep2d.profiles[index].sketch_serialized=profile.serialized();
        const auto request=document::PartDocument::sweep2d_request(cut);
        const auto body=kernel.evaluate_history({{cut.id,request,kernel::BooleanOperation::Add}}).back();
        const auto frame=sketcher::Sketch::from_serialized(cut.sweep2d.path_sketch);
        for(const auto& point:body.mesh.vertices) {
            const double offset=document::helical_geometry::dot(document::helical_geometry::sub(point,frame.resolved_origin),frame.resolved_normal);
            require(offset>=std::min(0.,height)-1e-6 && offset<=std::max(0.,height)+1e-6,
                "Planar half-turn flipped the authored profile side");
        }
        const double length=140+(std::numbers::pi-4)*12;
        const double expected=(length-40./3)*25*std::numbers::pi;
        close(body.volume,expected,"Planar quarter-circle sweep has incorrect volume");
        if(!rotated) {
            native.history={base,cut};native.history.back().combine_mode=document::CombineMode::Subtract;
            const auto result=kernel.evaluate_history(native.kernel_operations());
            close(result.back().volume,result.front().volume-(outside?0:expected),
                "Planar U sweep did not subtract its intersecting profile");
        }
    }
    if(argc==2) {
        std::vector<kernel::BodyResult> cache;
        auto native=document::PartDocument::load(std::filesystem::u8path(argv[1]),&cache);
        const auto calculated=kernel.evaluate_history(native.kernel_operations());
        require(!calculated.empty(),"Part has no calculated body to inspect");
        std::size_t boundaries=0,hidden=0;
        for(const auto& edge:calculated.back().mesh.edges) if(edge.reference.semantic_key.find("sweep:")!=std::string::npos &&
            edge.edge_treatment_side_references.size()==2) {
            ++boundaries;if(edge.parameter_seam)++hidden;
        }
        std::cout<<"Sweep boundary edges="<<boundaries<<" hidden="<<hidden<<" volume="<<calculated.back().volume<<std::endl;
        require(boundaries>0&&hidden==0,"A real Sweep cut boundary is hidden as a parameter seam");
        return 0;
    }
    auto doc=document::PartDocument::create_default();
    const auto calculate=[&](const auto& c){doc.history={c};return kernel.evaluate_history(doc.kernel_operations()).back();};
    for(bool open:{false,true}) {
        auto c=fixture(false,open);c.sweep2d.result_type=document::ProfileResultType::Surface;
        c.sweep_precision.custom_tolerance=.001;
        const auto body=calculate(c);
        close(body.volume,0,"Surface Sweep acquired volume");
        close(body.surface_area,open?80:80*std::numbers::pi,"Surface Sweep area");
        require(!body.mesh.original_references.triangle_references.empty(),"Surface references missing");
        for(const auto& face:body.mesh.original_references.triangle_references)
            require(face.surface_result&&!face.semantic_key.starts_with("sweep:cap:"),"Surface acquired solid cap or lost surface flag");
        if(open) {
            const auto profile=sketcher::Sketch::from_serialized(c.sweep2d.profiles.front().sketch_serialized);
            for(const auto& point:profile.points) {
                require(std::ranges::any_of(body.mesh.original_references.points,[&](const auto& p){return p.reference.semantic_key.ends_with(":from:"+point.id);}),"Surface endpoint ancestry missing");
            }
        }
        const auto file=std::filesystem::temp_directory_path()/"zima-surface-sweep2d.prtz";
        doc.save(file,{body});auto loaded=document::PartDocument::load(file);std::filesystem::remove(file);
        require(loaded.history.front().sweep2d.result_type==document::ProfileResultType::Surface,"Surface mode not persisted");
        c.combine_mode=document::CombineMode::Subtract;
        bool rejected=false;try {static_cast<void>(calculate(c));}catch(const std::exception&){rejected=true;}
        require(rejected,"Surface subtraction accepted");
    }
    {
        auto c=fixture();c.sweep2d.result_type=document::ProfileResultType::Surface;c.sweep_precision.custom_tolerance=.001;
        auto profile=sketcher::Sketch::from_serialized(c.sweep2d.profiles.front().sketch_serialized);
        static_cast<void>(profile.add_circle(0,0,1));c.sweep2d.profiles.front().sketch_serialized=profile.serialized();
        const auto surface=calculate(c);close(surface.surface_area,120*std::numbers::pi,"Surface inner contour area missing");
        auto box=zima::test::rectangular_feature(doc,{10,10,10});doc.history={box,c};
        const auto combined=kernel.evaluate_history(doc.kernel_operations()).back();
        close(combined.volume,1000,"Surface changed preceding solid volume");
        close(combined.surface_area,600+surface.surface_area,"Surface and solid areas did not accumulate");
    }
    // A tube cut along a box face can retain two surface p-curves on an
    // intersection edge. It still separates two faces and is not a seam.
    {
        auto box=zima::test::rectangular_feature(doc,{100,80,50});
        auto cut=fixture();cut.combine_mode=document::CombineMode::Subtract;
        cut.placement.x=25;cut.placement.y=40;cut.placement.rotation_y=90;cut.placement.rotation_z=90;
        doc.history={box,cut};
        const auto body=kernel.evaluate_history(doc.kernel_operations()).back();
        std::size_t boundaries=0;
        for(const auto& edge:body.mesh.edges) if(edge.reference.semantic_key.find("sweep:")!=std::string::npos &&
            edge.edge_treatment_side_references.size()==2) {
            ++boundaries;require(!edge.parameter_seam,"Sweep/box intersection was incorrectly marked as a parameter seam");
        }
        require(boundaries>0,"Sweep cut fixture has no two-face boundaries");
    }
    for(bool arc:{false,true}) {
        auto c=fixture(arc);const double length=arc?5*std::numbers::pi:20;
        const auto body=calculate(c);close(body.volume,4*std::numbers::pi*length,"Constant profile Sweep volume");
        const auto guide=sketcher::Sketch::from_serialized(c.sweep2d.path_sketch);
        const auto source=arc?guide.arcs.front().id:guide.segments.front().id;
        require(std::ranges::count_if(body.mesh.edges,[&](const auto& e){return e.reference.semantic_key=="centerline:from:"+source&&e.dash_dot;})==1,
            "Source curve centerline was lost or split into approximation identities");
        std::set<std::string> caps;
        for(const auto& r:body.mesh.original_references.triangle_references)if(r.semantic_key.starts_with("sweep:cap:"))caps.insert(r.semantic_key);
        require(caps.size()==2,"Missing persisted Sweep end caps");
        for (const auto* role : {"start:from:","end:from:"}) {
            const auto key=std::string("sweep:path-point:")+role+source;
            document::Placement attachment;attachment.references={{{},c.id,key}};
            require(document::resolve_placement(attachment,body.mesh.original_references),
                "2D Sweep endpoint cannot be used for placement");
            require(std::ranges::any_of(body.mesh.points,[&](const auto& p){return p.reference.semantic_key==key && p.always_visible;}),
                "2D Sweep endpoint is not visible");
        }
        c.placement.rotation_y=35;c.placement.x=7;
        const auto moved=calculate(c);
        close(moved.volume,body.volume,"Container placement changed Sweep volume");
        for (const auto& point : body.mesh.points) {
            if (!point.reference.semantic_key.starts_with("sweep:path-point:")) continue;
            document::Placement attachment;attachment.references={{{},c.id,point.reference.semantic_key}};
            require(document::resolve_placement(attachment,moved.mesh.original_references),
                "Moving 2D Sweep invalidates its endpoint identity");
        }
        const auto file=std::filesystem::temp_directory_path()/"zima-sweep2d-loft-contract.prtz";
        doc.save(file);auto loaded=document::PartDocument::load(file);std::filesystem::remove(file);
        close(kernel.evaluate_history(loaded.kernel_operations()).back().volume,body.volume,"Reload changed Sweep geometry");
        require(loaded.history.front().sweep2d.profiles.front().id==c.sweep2d.profiles.front().id,"Profile identity changed during persistence");
        profile_at(c,document::PartDocument::sweep2d_route(c).stations.back(),3);
        close(calculate(c).volume,std::numbers::pi*length*(4+6+9)/3,"Variable circular Loft volume");
    }
    for(bool open:{false,true})for(auto mode:{document::ThinMode::OneSide,document::ThinMode::OtherSide,document::ThinMode::Symmetric}) {
        auto c=fixture(false,open);c.sweep2d.result_type=document::ProfileResultType::Thin;c.sweep2d.thickness=.5;c.sweep2d.thin_mode=mode;
        const double area=open?2:mode==document::ThinMode::Symmetric?2*std::numbers::pi:mode==document::ThinMode::OneSide?1.75*std::numbers::pi:2.25*std::numbers::pi;
        close(calculate(c).volume,area*20,"Thin direction or thickness changed");
        const auto last=document::PartDocument::sweep2d_route(c).stations.back();profile_at(c,last,3,open);
        if(open) {
            for(auto& profile:c.sweep2d.profiles){auto sketch=sketcher::Sketch::from_serialized(profile.sketch_serialized);
                profile.correspondence_start_point_id=sketch.segments.front().first_point_id;}
            close(calculate(c).volume,2.5*20,"Open Thin Loft volume");
        } else {
            const double r=mode==document::ThinMode::OneSide?2:mode==document::ThinMode::OtherSide?2.5:2.25;
            const auto frustum=[](double a,double b){return std::numbers::pi*20*(a*a+a*b+b*b)/3;};
            close(calculate(c).volume,frustum(r,r+1)-frustum(r-.5,r+.5),"Closed Thin Loft volume");
        }
        const auto original=c.sweep2d.profiles.front().sketch_serialized;
        static_cast<void>(document::PartDocument::sweep2d_preview_mesh(c));
        require(c.sweep2d.profiles.front().sketch_serialized==original,"Preview mutated source Sketch");
    }
    // C and K correspondence share the same profile implementation as 3D.
    for(bool keypoints:{false,true}) {
        auto c=fixture();auto& profile=c.sweep2d.profiles.front();
        auto sketch=sketcher::Sketch::from_serialized(profile.sketch_serialized);
        for(unsigned q=0;q<4;++q){const double a=q*std::numbers::pi/2;const auto point=sketch.add_point(2*std::cos(a),2*std::sin(a));
            if(keypoints)static_cast<void>(sketch.add_point_reference_constraint(point,"sketch_keypoint:circle:"+sketch.circles.front().id+":"+std::to_string(q)));
            else static_cast<void>(sketch.add_point_on_circle_constraint(point,sketch.circles.front().id));}
        profile.sketch_serialized=sketch.serialized();
        const auto index=document::PartDocument::ensure_sweep2d_profile(c,document::PartDocument::sweep2d_route(c).stations.back().point_id,true);
        auto rectangle=sketcher::Sketch::from_serialized(c.sweep2d.profiles[index].sketch_serialized);static_cast<void>(rectangle.add_rectangle(-2,-2,2,2));
        c.sweep2d.profiles[index].sketch_serialized=rectangle.serialized();
        require(calculate(c).volume>0,"C/K circle to rectangle Loft failed");
        {
            auto surface=c;surface.sweep2d.result_type=document::ProfileResultType::Surface;
            const auto body=calculate(surface);
            require(!body.mesh.triangle_references.empty(),"Variable Surface has no geometry");
            const auto prefix="sweep:"+document::PartDocument::sweep2d_request(surface).path_segments.front().source_id+
                ":profile:"+surface.sweep2d.profiles.front().id+":from:";
            for(const auto* refs:{&body.mesh.triangle_references,&body.mesh.original_references.triangle_references}) {
                require(!refs->empty(),"Variable Surface has no original ancestry");
                for(const auto& face:*refs)require(face.owner_id==surface.id&&face.surface_result&&
                    face.semantic_key.starts_with(prefix),"Variable Surface lost its unique start-profile parent or yellow style");
            }
            auto hidden=body.mesh;kernel::hide_surface_results(hidden);
            require(hidden.triangles.empty(),"Variable Surface cannot be hidden by result type");
        }
        const auto preview=document::PartDocument::sweep2d_preview_mesh(c);
        require(preview.constraint_markers.size()==9&&preview.constraint_markers[1].label=="1 – začátek",
            "Numbered profile correspondence preview is missing");
        c.sweep2d.result_type=document::ProfileResultType::Thin;c.sweep2d.thickness=.2;
        require(calculate(c).volume>0,"C/K Thin Loft failed");
    }
    // Keep the original 2D Sweep support for closed profiles with holes.
    auto hollow=fixture();
    auto add_hole=[](document::Sweep3DProfile& p,double radius){auto sketch=sketcher::Sketch::from_serialized(p.sketch_serialized);
        static_cast<void>(sketch.add_circle(0,0,radius));p.sketch_serialized=sketch.serialized();};
    add_hole(hollow.sweep2d.profiles.front(),1);close(calculate(hollow).volume,60*std::numbers::pi,"Annular profile Sweep volume");
    profile_at(hollow,document::PartDocument::sweep2d_route(hollow).stations.back(),3);
    add_hole(hollow.sweep2d.profiles.back(),1.5);
    close(calculate(hollow).volume,std::numbers::pi*20/3*(4+6+9-1-1.5-2.25),"Annular profile Loft volume");
    // Real points inside a segment become persistent, independently editable stations.
    auto marked=fixture();auto guide=sketcher::Sketch::from_serialized(marked.sweep2d.path_sketch);
    const auto middle=guide.add_point(0,10);marked.sweep2d.path_sketch=guide.serialized();
    auto route=document::PartDocument::sweep2d_route(marked);
    require(route.stations.size()==4&&route.stations[1].point_id==middle&&route.stations[2].point_id==middle,"Interior path point did not create stations");
    profile_at(marked,route.stations[1],3);profile_at(marked,route.stations[2],3);profile_at(marked,route.stations.back(),4);
    close(calculate(marked).volume,std::numbers::pi*10/3*(4+6+9+9+12+16),"Piecewise multi-profile Loft volume");
    // Referencing a path plane is independent of all container placement rows.
    auto attached=fixture();const auto geometry=doc.origin_viewer_mesh().original_references;
    const auto plane_ref=std::ranges::find_if(geometry.triangle_references,[](const auto& r){return r.semantic_key=="origin:plane:xz";});
    require(plane_ref!=geometry.triangle_references.end(),"Missing origin plane fixture");
    attached.sweep2d.path_plane=document::ConstructionReference{plane_ref->instance_path,plane_ref->owner_id,plane_ref->semantic_key};
    const auto placement=attached.placement;const auto first_id=attached.sweep2d.profiles.front().id;
    document::PartDocument::resolve_sweep2d_planes(attached,geometry);
    auto plane=sketcher::Sketch::from_serialized(attached.sweep2d.path_sketch);
    require(std::abs(plane.resolved_normal.y)>1-1e-7,"Path plane reference did not determine the plane");
    require(attached.placement==placement,"Path plane change changed container placement");
    attached.sweep2d.path_plane->semantic_key="origin:plane:yz";
    document::PartDocument::resolve_sweep2d_planes(attached,geometry);
    plane=sketcher::Sketch::from_serialized(attached.sweep2d.path_sketch);
    require(std::abs(plane.resolved_normal.x)>1-1e-7&&attached.sweep2d.profiles.front().id==first_id,"Changing path plane lost profile identity");
    close(calculate(attached).volume,80*std::numbers::pi,"Path plane change altered volume");
    auto invalid=attached;invalid.sweep2d.path_plane->owner_id=invalid.id;
    bool rejected=false;try{document::PartDocument::resolve_sweep2d_planes(invalid,geometry);}catch(...){rejected=true;}
    require(rejected,"Self-referencing path plane was accepted");
    // Child path planes use the owning Origin without modifying placement.
    for(const auto* key:{"origin:plane:xy","origin:plane:yz","origin:plane:xz"}) {
        auto local=fixture();local.placement.x=12;local.placement.y=-3;local.placement.z=8;local.placement.rotation_y=25;
        const auto placement=local.placement;
        local.sweep2d.path_plane=document::ConstructionReference{{},local.container_origin.id,key};
        document::PartDocument::resolve_sweep2d_planes(local,{});
        const auto sketch=sketcher::Sketch::from_serialized(local.sweep2d.path_sketch);
        require(local.placement==placement,"Own path plane changed shared container placement");
        close(sketch.resolved_origin.x,12,"Own plane lost X translation");
        close(sketch.resolved_origin.y,-3,"Own plane lost Y translation");
        close(sketch.resolved_origin.z,8,"Own plane lost Z translation");
        close(calculate(local).volume,80*std::numbers::pi,"Own path plane changed sweep volume");
        local.placement.x=29;document::PartDocument::resolve_sweep2d_planes(local,{});
        close(sketcher::Sketch::from_serialized(local.sweep2d.path_sketch).resolved_origin.x,29,"Own path plane did not follow its parent");
    }
    // Arbitrary initial direction is valid; the profile plane follows its tangent.
    auto oblique=document::PartDocument::create_sweep2d_container();guide=sketcher::Sketch::from_serialized(oblique.sweep2d.path_sketch);
    static_cast<void>(guide.add_segment(0,0,12,16));oblique.sweep2d.path_sketch=guide.serialized();
    profile_at(oblique,document::PartDocument::sweep2d_route(oblique).stations.front(),2);
    close(calculate(oblique).volume,80*std::numbers::pi,"Oblique initial tangent changed profile plane");
    // A smooth Sketch spline remains curved across every approximation span.
    auto spline=document::PartDocument::create_sweep2d_container();guide=sketcher::Sketch::from_serialized(spline.sweep2d.path_sketch);
    static_cast<void>(guide.add_bspline({{0,0},{0,10},{10,20},{20,20}}));spline.sweep2d.path_sketch=guide.serialized();
    profile_at(spline,document::PartDocument::sweep2d_route(spline).stations.front(),1);
    require(calculate(spline).volume>0,"Spline Sweep failed");
    profile_at(spline,document::PartDocument::sweep2d_route(spline).stations.back(),2);
    require(calculate(spline).volume>0,"Spline Loft failed");
    auto equation=document::PartDocument::create_sweep2d_container();
    auto path=sketcher::Sketch::from_serialized(equation.sweep2d.path_sketch);
    sketcher::set_equation(path,{},{"30*sin(t)","30*(1-cos(t))","0","pi/2",""});
    equation.sweep2d.path_sketch=path.serialized();
    const auto stations=document::PartDocument::sweep2d_route(equation).stations;
    profile_at(equation,stations.front(),1);
    close(calculate(equation).volume,15*std::numbers::pi*std::numbers::pi,"Equation Sweep volume");
    profile_at(equation,stations.back(),2);
    const auto blend=calculate(equation);
    require(blend.calculation_errors.empty()&&blend.volume>150&&blend.volume<600,"Equation SweepBlend failed");
    auto collapsed=fixture();collapsed.sweep2d.result_type=document::ProfileResultType::Thin;collapsed.sweep2d.thickness=10;
    rejected=false;try{static_cast<void>(calculate(collapsed));}catch(...){rejected=true;}require(rejected,"Collapsing thickness was accepted");
    std::cout<<"2D Sweep/Loft contracts passed"<<std::endl;return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
