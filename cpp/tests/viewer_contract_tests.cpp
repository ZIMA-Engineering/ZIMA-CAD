#include <zima/kernel/transition_edge_display.hpp>
#include <zima/kernel/state_display.hpp>
#include <zima/viewer/picking.hpp>
#include <zima/viewer/face_triangle_index.hpp>
#include <zima/viewer/sweep_axis_route.hpp>
#include <zima/viewer/infinite_line.hpp>
#include <zima/viewer/shading.hpp>
#include <zima/viewer/shading_prefix.hpp>
#include <zima/document/body_flexibility.hpp>
#include "shading_reference.hpp"
#include "inspected_face_reference.hpp"
#include <zima/viewer/silhouette.hpp>
#include "../app/construction_reference_candidate_policy.hpp"
#include "../app/sketch_point_pick_priority.hpp"
#include "../app/sketch_external_reference_kind.hpp"

#include <cmath>
#include <cstring>
#include <limits>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <chrono>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

#include "visible_reference_picking.inc"
#include "reference_face_packet_contract.inc"
#include "assembly_shading_contract.inc"
#include <zima/viewer/assembly_midpoints.hpp>

static void verify_assembly_midpoints() {
    using namespace zima;
    kernel::ViewerReferenceGeometry geometry;
    require(viewer::assembly_midpoints(geometry).empty(),"Empty scene generated a midpoint");
    for(unsigned i=0;i<150;++i) {
        kernel::ViewerEdge edge;
        edge.reference={"owner-"+std::to_string(i%9),"line-"+std::to_string(i%7),std::to_string(i)};
        edge.exact_spline=kernel::BSplineGeometry{1,{{1.,2.,3.},{4.,5.,6.}},{0.,0.,1.,1.},{1.,1.}};
        edge.surface_result=i%2;
        geometry.edges.push_back(edge);
        if(i%5==0)geometry.points.push_back(*kernel::edge_midpoint(edge));
        if(i%4==0) {
            if(i%8==0)edge.exact_spline->poles[0].y+=1.;
            else std::ranges::reverse(edge.exact_spline->poles);
            geometry.edges.push_back(edge);
        }
        if(i%17==0) {
            edge.parameter_seam=true;
            geometry.edges.push_back(edge);
        }
    }
    for(int pass=0;pass<2;++pass) {
        const auto actual=viewer::assembly_midpoints(geometry);
        const auto expected=kernel::prepared_edge_midpoints(geometry);
        require(!expected.empty()&&actual.size()==expected.size(),"Assembly midpoint ambiguity changed");
        for(std::size_t i=0;i<expected.size();++i)
            require(actual[i].reference==expected[i].reference&&actual[i].position==expected[i].position&&
                    actual[i].always_visible==expected[i].always_visible&&actual[i].surface_result==expected[i].surface_result,
                "Assembly midpoint order, owner, occurrence, coordinates or display changed");
        std::ranges::reverse(geometry.edges);
    }
}

static void verify_face_membership() {
    using namespace zima;
    viewer::FaceTriangleIndex index;
    kernel::FaceReferenceArray faces;
    const auto append=[&](const char* path,const char* key) {
        faces.push_back(kernel::FaceReference{"owner",key,path});
    };
    const auto check=[&](std::size_t reused) {
        index.update(faces);
        require(index.reused_triangles()==reused,"Wrong reused triangle count");
        const auto& input=std::as_const(faces);
        for(const auto path:{"","left","right"})for(const auto key:{"plane","cut","round"}) {
            const auto group=index.lookup({"owner",key,path});
            std::size_t slot{};
            for(std::size_t i=0;i<input.size();++i)
                if(input[i].instance_path==path&&input[i].semantic_key==key)
                    require(slot<group.size()&&group[slot++]==i,"Wrong occurrence or triangle offset");
            require(slot==group.size(),"Stale or duplicate face membership");
        }
    };
    append("left","plane");append("right","plane");append("right","plane");
    append("right","round");append("right","plane");append("","plane");append("right","plane");
    faces.compact();check(0);check(7);
    auto saved=index;
    faces.clear();append("left","cut");append("left","cut");
    append("right","plane");append("right","plane");append("right","round");append("right","plane");
    append("","plane");append("right","plane");check(6);
    faces[2].semantic_key="cut";check(4);
    require(saved.lookup({"owner","plane","right"})[0]==1,"Editing changed a parked face index");
    faces.clear();check(0);
}

static void verify_infinite_reference_viewport() {
    // A planar face projects to an infinite Sketch support. Its original seed
    // can leave the viewport by millions of pixels during zoom/pan.
    for (const QSizeF viewport : {QSizeF(800,600), QSizeF(1920,1080)})
        for (const double angle : {0., .3, 1.5707963267948966, 2.4})
            for (const double zoom : {1., 100., 1000000.})
                for (const double along : {-100., 100.}) {
                    const QPointF unit(std::cos(angle),std::sin(angle));
                    const QPointF center(viewport.width()/2,viewport.height()/2);
                    const QPointF normal(-unit.y(),unit.x());
                    const QPointF crossing=center+normal*40.;
                    const QPointF first=crossing+unit*(along*zoom);
                    for (const double order : {-1.,1.}) {
                        const auto line=zima::viewer::screen_infinite_line(first,first+unit*(20.*zoom*order),viewport);
                        const auto delta=line.p2()-line.p1();
                        const auto to_crossing=crossing-line.p1();
                        const double t=(to_crossing.x()*delta.x()+to_crossing.y()*delta.y())/(delta.x()*delta.x()+delta.y()*delta.y());
                        require(t>0&&t<1,"Infinite face reference disappeared after zoom/pan");
                        require(QLineF(line.pointAt(t),crossing).length()<.0001,"Infinite reference moved off its exact support");
                    }
                }
    require(zima::viewer::screen_infinite_line({1,1},{1,1},{800,600}).isNull(),"Degenerate reference generated a visible line");
}

static void verify_treatment_surface_selection() {
    using namespace zima;using viewer::CandidateKind;
    for(bool reverse:{false,true}) {
        kernel::ViewerMesh mesh;
        mesh.points={{{0,0,0},{"end-profile","point:reference:first",{}},{},true,true},
                     {{0,0,0},{"end-profile","point:endpoint:first",{}},{},true,false}};
        if(reverse)std::ranges::reverse(mesh.points);
        const auto candidates=viewer::filter_candidates(
            viewer::ordered_viewer_candidates(mesh,{0,0,10},{0,0,-1},.01),{CandidateKind::SketchPoint});
        require(candidates.size()==2&&candidates.front().semantic_key=="point:endpoint:first",
            "Zero-correction profile endpoint lost selection to its construction anchor");
        require(candidates.back().semantic_key=="point:reference:first",
            "Construction anchor disappeared from candidate cycling");
    }
    for(const auto role:{"fillet:face:rounded-corner","chamfer:face:beveled-corner"}) {
        kernel::ViewerMesh mesh;
        mesh.vertices={{-10,-10,0},{10,-10,0},{0,10,0}};mesh.triangles={0,1,2};
        mesh.triangle_references={{"treatment",role,{}}};
        mesh.edges.push_back({{{-3,0,1},{3,0,1}},{"preceding-sketch","segment:baseline",{}}});
        const auto offered=[&]{return viewer::ordered_viewer_candidates(mesh,{0,0,10},{0,0,-1},.2);};
        const auto containers=viewer::filter_candidates(offered(),{CandidateKind::Container});
        require(!containers.empty()&&containers.front().owner_id=="treatment","Visible treatment lost ordinary selection to its preceding Sketch");
        const auto references=viewer::filter_candidates(offered(),{CandidateKind::Face});
        require(references.size()==1&&references.front().owner_id=="treatment"&&references.front().semantic_key==role,"Treatment selection changed the real face reference");
        const auto curves=viewer::filter_candidates(offered(),{CandidateKind::SketchSegment});
        require(curves.size()==1&&curves.front().owner_id=="preceding-sketch","Explicit Sketch selection lost its original curve");
        kernel::ViewerPoint point{{0,0,2},{"native-point","point",{}},"Point",true};point.display_owner_id="native-point";
        mesh.points={point};const auto points=viewer::filter_candidates(offered(),{CandidateKind::Container});
        require(points.front().owner_id=="native-point","Treatment surface hid an explicit foreground datum marker");mesh.points.clear();
        mesh.vertices.insert(mesh.vertices.end(),{{-10,-10,2},{10,-10,2},{0,10,2}});mesh.triangles.insert(mesh.triangles.end(),{3,4,5});
        mesh.triangle_references.push_back({"foreground","front-panel",{}});
        const auto hidden=viewer::filter_candidates(offered(),{CandidateKind::Container});
        require(hidden.front().owner_id=="foreground","Hidden treatment stole selection through a foreground face");
    }
}
static void verify_picking_acceleration() {
    using namespace zima;
    kernel::ViewerMesh mesh,references;
    for(int y=0;y<50;++y)for(int x=0;x<50;++x) {
        const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(),{{double(x),double(y),5},{x+.9,double(y),5},{double(x),y+.9,5}});
        mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2});
        mesh.triangle_references.push_back({"source","face:"+std::to_string(x+y*50),x%2?"a/b":""});
        mesh.edges.push_back({{{double(x),double(y),5},{x+.9,y+.9,5}},
            {"source","edge:"+std::to_string(x+y*50),x%2?"a/b":""}});
    }
    mesh.triangles.insert(mesh.triangles.end(),{0,1,2,999999,0,1});
    mesh.triangle_references.push_back({"other","coincident","a/c"});
    mesh.triangle_references.push_back({{}, {},"unreferenced"});
    auto infinite=mesh.edges.front();infinite.reference={"infinite","axis-edge",{}};infinite.infinite=true;
    mesh.edges.push_back(infinite);
    mesh.points.push_back({{0,0,5},{"sketch","external_point:sketch_origin",{}}});
    mesh.axes.push_back({{0,0,5},{1,0,0},10,{"sketch","sketch_axis:x",{}}});
    mesh.axes.push_back({{0,0,5},{0,1,0},10,{"sketch","sketch_axis:y",{}}});
    for(int end=0;end<2;++end) {
        kernel::ViewerEdge ring;ring.display_owner_id="thread";
        ring.reference={"thread",end?"thread:wire:main:end":"thread:wire:main:start","repeat-thread"};
        for(int i=0;i<=24;++i) {
            const auto angle=i*2*std::numbers::pi/24;
            ring.points.push_back({std::cos(angle),end?1.:-1.,5+std::sin(angle)});
        }
        mesh.edges.push_back(std::move(ring));
    }
    references=mesh;
    const viewer::PickingIndex display(mesh),source(references);
    const viewer::PickingMetadata metadata(mesh,references,&display,&source);
    std::size_t tested{};
    for(bool result_faces:{false,true})for(bool original_containers:{false,true})for(bool original_faces:{false,true})
        for(int i=0;i<18;++i) {
            const kernel::Vec3 o{i%3==0?-.01:double(i*3),i%4==0?.0:double(i*2),i%2?10.0:0.0};
            const kernel::Vec3 d{i%5==0?.03:0.,i%7==0?.02:0.,i%2?-2.:1.};
            const double tolerance=i%3==0?.2:.001;
            const auto expected=viewer::ordered_viewer_candidates(mesh,references,o,d,tolerance,result_faces,original_containers,original_faces);
            const auto actual=viewer::ordered_viewer_candidates(mesh,references,o,d,tolerance,result_faces,original_containers,original_faces,&display,&source);
            const auto reused=viewer::ordered_viewer_candidates(mesh,references,o,d,tolerance,result_faces,original_containers,original_faces,&display,&source,{},&metadata);
            require(actual==expected&&reused==expected,"Spatial/metadata acceleration changed exact ordered candidates or equal-depth ties");++tested;
        }
    require(display.triangles({.1,.1,0},{0,0,1}).size()<mesh.triangles.size()/30,
        "Spatial index did not reduce exact triangle tests");
    for(auto& p:mesh.vertices)p.z+=7;
    for(auto& edge:mesh.edges)for(auto& p:edge.points)p.z+=7;
    const viewer::PickingIndex changed(mesh);
    require(viewer::ordered_viewer_candidates(mesh,references,{.1,.1,0},{0,0,1},.1,true,true,true,&changed,&source)==
        viewer::ordered_viewer_candidates(mesh,references,{.1,.1,0},{0,0,1},.1,true,true,true),
        "Rebuilt spatial index retained old source geometry");
    // View-sized datum tails move outside their original boxes. Compare the
    // complete candidate order against an independent unindexed traversal.
    const auto edge_begin=mesh.edges.size(),triangle_begin=mesh.triangles.size()/3;
    const auto vertex_begin=static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(),{{-1,-1,3},{1,-1,3},{1,1,3},{-1,1,3}});
    mesh.triangles.insert(mesh.triangles.end(),{vertex_begin,vertex_begin+1,vertex_begin+2,vertex_begin,vertex_begin+2,vertex_begin+3});
    mesh.triangle_references.insert(mesh.triangle_references.end(),2,{"datum","plane","nested/source"});
    mesh.edges.push_back({{{-1,-1,3},{1,-1,3},{1,1,3},{-1,1,3},{-1,-1,3}},{"datum","border","nested/source"}});
    const viewer::PickingIndex scalable(mesh,edge_begin,triangle_begin);
    const viewer::PickingMetadata scalable_metadata(mesh,references,&scalable,&source);
    for(double scale:{.01,.5,20.,2.,-1.,1.}) {
        const std::array<kernel::Vec3,4> corners{{{-scale,-scale,3},{scale,-scale,3},{scale,scale,3},{-scale,scale,3}}};
        for(std::size_t i=0;i<4;++i)mesh.vertices[vertex_begin+i]=corners[i];
        for(std::size_t i=0;i<5;++i)mesh.edges.back().points[i]=corners[i%4];
        for(bool result_faces:{false,true})for(bool original_containers:{false,true})for(bool original_faces:{false,true})
            for(double fraction:{-.999,-.5,0.,.5,.999,1.001,2.}) {
                const kernel::Vec3 origin{scale*fraction,scale*.37,30},direction{0,0,-1};
                require(viewer::ordered_viewer_candidates(mesh,references,origin,direction,.02,result_faces,original_containers,original_faces,&scalable,&source,{},&scalable_metadata)==
                    viewer::ordered_viewer_candidates(mesh,references,origin,direction,.02,result_faces,original_containers,original_faces),
                    "Coordinate-only tail update changed ordered picking candidates");
                ++tested;
            }
    }
    // Same geometry can acquire different source membership/occurrence identity.
    // Only rebuilding metadata is valid; neither a matching vertex count nor a
    // stationary camera authorizes reuse of the previous identities.
    for(int edit=0;edit<3;++edit) {
        references.triangle_references.front().owner_id="changed-source-"+std::to_string(edit);
        references.triangle_references.front().instance_path=edit%2?"a/b":"a/c";
        const viewer::PickingIndex updated_source(references);
        const viewer::PickingMetadata updated(mesh,references,&scalable,&updated_source);
        for(bool original:{false,true})
            require(viewer::ordered_viewer_candidates(mesh,references,{.1,.1,30},{0,0,-1},.2,true,original,original,&scalable,&updated_source,{},&updated)==
                viewer::ordered_viewer_candidates(mesh,references,{.1,.1,30},{0,0,-1},.2,true,original,original),
                "Metadata rebuild retained previous native source membership");
    }
    std::cout<<"Picking acceleration: "<<tested<<" complete candidate lists equal; changed-source rebuild passed\n";
}

#include "face_region_picking_contract.inc"

static void verify_picking_tree_reuse() {
    using namespace zima;
    kernel::ViewerMesh initial;
    for(int y=0;y<8;++y)for(int x=0;x<8;++x) {
        const auto first=static_cast<std::uint32_t>(initial.vertices.size());
        initial.vertices.insert(initial.vertices.end(),{{double(x),double(y),5},{x+.9,double(y),5},{double(x),y+.9,5}});
        initial.triangles.insert(initial.triangles.end(),{first,first+1,first+2});
        initial.triangle_references.push_back({"source","face:"+std::to_string(x+y*8),"nested/a"});
        initial.edges.push_back({{{double(x),double(y),5},{x+.3,y+.3,5},{x+.9,y+.9,5}},
            {"source","edge:"+std::to_string(x+y*8),"nested/a"}});
    }
    const viewer::PickingIndex previous(initial);
    require(previous.spatial_tree_build_count()==2,"Initial picking index did not build both spatial trees");
    std::size_t comparisons{};
    for(int edit=0;edit<26;++edit) {
        auto mesh=initial;
        auto edge_begin=std::numeric_limits<std::size_t>::max(),triangle_begin=edge_begin;
        std::size_t expected_builds{};
        switch(edit) {
        case 0: break;
        case 1:
            for(auto& face:mesh.triangle_references){face.owner_id="replacement";face.instance_path="nested/b";face.semantic_key+="-new";}
            for(auto& edge:mesh.edges){edge.reference.owner_id="replacement";edge.reference.instance_path="nested/b";}
            break;
        case 2:
            mesh.points.push_back({{.2,.2,7},{"point","point","nested/b"}});
            mesh.axes.push_back({{.2,.2,7},{0,1,0},4,{"axis","axis","nested/b"}});break;
        case 3:
            // Same boxes, different exact intersections. Only broad-phase
            // geometry is reusable, never hit results or reference metadata.
            mesh.vertices[2].x=.6;mesh.edges[0].points[1].y=.7;break;
        case 4: for(auto& point:mesh.vertices)point.z+=3;expected_builds=1;break;
        case 5: for(auto& edge:mesh.edges)for(auto& point:edge.points)point.x+=3;expected_builds=1;break;
        case 6:
            for(auto& point:mesh.vertices)point.z+=3;
            for(auto& edge:mesh.edges)for(auto& point:edge.points)point.x+=3;
            expected_builds=2;break;
        case 7:
            for(int corner=0;corner<3;++corner)std::swap(mesh.triangles[corner],mesh.triangles[3+corner]);
            std::swap(mesh.triangle_references[0],mesh.triangle_references[1]);expected_builds=1;break;
        case 8: std::swap(mesh.edges[0],mesh.edges[1]);expected_builds=1;break;
        case 9:
            mesh.triangles.insert(mesh.triangles.end(),{0,1,2});mesh.triangle_references.push_back({"copy","face","nested/c"});
            expected_builds=1;break;
        case 10: mesh.triangles.resize(mesh.triangles.size()-3);mesh.triangle_references.pop_back();break;
        case 11: mesh.triangles[3]=999999;expected_builds=1;break;
        case 12: mesh.edges[1].infinite=true;expected_builds=1;break;
        case 13: mesh.edges[1].points.clear();expected_builds=1;break;
        case 14:
        case 15: {
            triangle_begin=64;edge_begin=64;
            const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
            const double extent=edit==14?20.:.001;
            mesh.vertices.insert(mesh.vertices.end(),{{-extent,-extent,8},{extent,-extent,8},{0,extent,8}});
            mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2});
            mesh.triangle_references.push_back({"new-datum","plane","nested/c"});
            mesh.edges.push_back({{{-extent,-extent,8},{extent,-extent,8},{0,extent,8}},
                {"new-datum","border","nested/c"}});break;
        }
        case 16: triangle_begin=63;edge_begin=63;break;
        case 17:
            mesh.vertices[0].z=std::numeric_limits<double>::infinity();
            mesh.edges[0].points[0].z=std::numeric_limits<double>::infinity();expected_builds=2;break;
        case 18:
            mesh.vertices[0].x=-0.;mesh.edges[0].points[0].x=-0.;expected_builds=2;break;
        case 19:
            mesh.triangles.resize(96);mesh.triangle_references.resize(32);mesh.edges.resize(40);break;
        case 20:
            mesh.triangles.clear();mesh.triangle_references.clear();mesh.edges.clear();break;
        case 21:
            mesh.triangles.back()=999999;mesh.edges.back().infinite=true;break;
        case 22:
            mesh.triangles.resize(15);mesh.triangle_references.resize(5);mesh.edges.resize(7);
            mesh.vertices[2].z+=1;mesh.edges[3].points[1].z+=1;expected_builds=2;break;
        case 23:
            mesh.triangles.erase(mesh.triangles.begin(),mesh.triangles.begin()+3);
            mesh.triangle_references.erase(mesh.triangle_references.begin());
            mesh.edges.erase(mesh.edges.begin());expected_builds=2;break;
        case 24:
            triangle_begin=0;edge_begin=0;break;
        case 25:
            mesh.triangles.resize(15);mesh.triangle_references.resize(5);mesh.edges.resize(7);expected_builds=2;break;
        }
        const viewer::PickingIndex fresh(mesh,edge_begin,triangle_begin),reused(mesh,edge_begin,triangle_begin,&previous);
        require(reused.spatial_tree_build_count()==expected_builds,"Picking tree reuse/build counts did not follow actual bounds");
        require(reused.faces()==fresh.faces(),"Reused spatial tree retained stale face identities");
        const viewer::PickingMetadata metadata(mesh,mesh,&reused,&reused);
        for(const auto& origin:std::array<kernel::Vec3,2>{{{0,0,std::numeric_limits<double>::quiet_NaN()},
                {std::numeric_limits<double>::infinity(),0,0}}}) {
            require(reused.triangles(origin,{0,0,-1})==fresh.triangles(origin,{0,0,-1})&&
                reused.edges(origin,{0,0,-1},.05)==fresh.edges(origin,{0,0,-1},.05),
                "Retained prefix leaked suffix indices in nonfinite-ray fallback");
        }
        for(bool result:{false,true})for(bool containers:{false,true})for(bool faces:{false,true})
            for(int ray=0;ray<24;++ray) {
                const kernel::Vec3 origin{ray%8+.2,ray/8+.4,ray%2?12.:0.};
                const kernel::Vec3 direction{ray%3?.0:.1,ray%5?.0:-.1,ray%2?-1.:1.};
                const auto expected=viewer::ordered_viewer_candidates(mesh,mesh,origin,direction,.05,result,containers,faces);
                require(viewer::ordered_viewer_candidates(mesh,mesh,origin,direction,.05,result,containers,faces,&reused,&reused,{},&metadata)==expected,
                    "Reused spatial tree changed complete candidate identities, order or exact hit distances");
                require(reused.triangles(origin,direction)==fresh.triangles(origin,direction)&&
                    reused.edges(origin,direction,.05)==fresh.edges(origin,direction,.05),"Reused broad phase changed candidate indices");
                ++comparisons;
            }
        // A subsequent publication must still be correct after sparse/invalid
        // input and changed helper tails, not merely on the first update.
        const viewer::PickingIndex restored(initial,64,64,&reused);
        require(viewer::ordered_viewer_candidates(initial,initial,{.2,.4,12},{0,0,-1},.05,true,true,true,&restored,&restored)==
            viewer::ordered_viewer_candidates(initial,initial,{.2,.4,12},{0,0,-1},.05,true,true,true),"Restored picking index retained a changed source");
    }
    std::cout<<"Picking tree reuse: 26 source/identity/tail mutations, "<<comparisons<<" complete candidate comparisons passed\n";

    auto supplemented=previous;
    std::size_t supplement_comparisons{};
    for(const auto count:{68u,71u,70u,64u,69u,67u,0u,66u,130u,131u,129u,64u}) {
        auto mesh=initial;
        for(std::size_t i=64;i<count;++i) {
            const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
            const double x=i%16,y=i/16;
            mesh.vertices.insert(mesh.vertices.end(),{{x,y,5},{x+.9,y,5},{x,y+.9,5}});
            mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2});
            mesh.triangle_references.push_back({"added","face:"+std::to_string(i),"nested/tail"});
            mesh.edges.push_back({{{x,y,5},{x+.9,y+.9,5}},{"added","edge:"+std::to_string(i),"nested/tail"}});
        }
        if(!count){mesh.vertices.clear();mesh.triangles.clear();mesh.triangle_references.clear();mesh.edges.clear();}
        if(count==67){mesh.triangles[65*3]=999999;mesh.edges[65].infinite=true;}
        const viewer::PickingIndex fresh(mesh),next(mesh,std::numeric_limits<std::size_t>::max(),
            std::numeric_limits<std::size_t>::max(),&supplemented);
        require(next.faces()==fresh.faces(),"Supplement retained stale current face identities");
        for(const auto origin:std::array<kernel::Vec3,2>{{{0,0,std::numeric_limits<double>::quiet_NaN()},
                {std::numeric_limits<double>::infinity(),0,0}}})
            require(next.triangles(origin,{0,0,-1})==fresh.triangles(origin,{0,0,-1})&&
                next.edges(origin,{0,0,-1},.05)==fresh.edges(origin,{0,0,-1},.05),
                "Supplement nonfinite fallback leaked a removed index");
        const viewer::PickingMetadata metadata(mesh,mesh,&next,&next);
        for(int ray=0;ray<160;++ray) {
            const kernel::Vec3 origin{ray%16+.2,ray/16+.4,12.},direction{0,0,-1};
            require(next.triangles(origin,direction)==fresh.triangles(origin,direction)&&
                next.edges(origin,direction,.05)==fresh.edges(origin,direction,.05),
                "Supplement changed broad-phase candidates or ordering");
            require(viewer::ordered_viewer_candidates(mesh,mesh,origin,direction,.05,true,true,true,&next,&next,{},&metadata)==
                viewer::ordered_viewer_candidates(mesh,mesh,origin,direction,.05,true,true,true),
                "Supplement changed exact hits, identity, distance or candidate order");
            ++supplement_comparisons;
        }
        if(count==68) {
            const viewer::PickingIndex identical(mesh,std::numeric_limits<std::size_t>::max(),
                std::numeric_limits<std::size_t>::max(),&next);
            require(identical.spatial_tree_build_count()==0,"Unchanged base and supplement rebuilt their trees");
            auto changed=mesh;changed.vertices[0].z+=1.;changed.edges[0].points[0].z+=1.;
            const viewer::PickingIndex invalidated(changed,std::numeric_limits<std::size_t>::max(),
                std::numeric_limits<std::size_t>::max(),&next);
            require(invalidated.spatial_tree_build_count()==2,"Changed base reused a stale supplemented index");
            const viewer::PickingIndex restored(mesh,std::numeric_limits<std::size_t>::max(),
                std::numeric_limits<std::size_t>::max(),&invalidated);
            require(restored.triangles({.2,.4,12},{0,0,-1})==fresh.triangles({.2,.4,12},{0,0,-1}),
                "Restoring a changed base reused stale geometry");
        }
        supplemented=next;
    }
    require(previous.triangles({.2,.4,12},{0,0,-1})==viewer::PickingIndex(initial).triangles({.2,.4,12},{0,0,-1}),
        "Incremental supplement mutated an immutable retained reader");
    std::cout<<"Picking tree supplements: 12 append/shrink/sparse/clear/rebase transitions, "
             <<supplement_comparisons<<" exact candidate comparisons passed\n";

    std::size_t tail_comparisons{};
    for(int baseline=0;baseline<4;++baseline) {
        auto base=initial;
        if(baseline==1)base.edges[0].infinite=true;
        if(baseline==2){base.edges[1].points.clear();base.triangles[3]=999999;}
        const auto dynamic=baseline==3?std::size_t{60}:std::numeric_limits<std::size_t>::max();
        const viewer::PickingIndex retained(base,dynamic,dynamic);
        const auto original_edges=retained.edges({.2,.4,12},{0,0,-1},.05);
        for(const auto count:{4u,1u,7u,0u,3u}) {
            auto mesh=base;
            for(unsigned i=0;i<count;++i) {
                kernel::ViewerEdge edge{{{double(i),0,8},{double(i),8,8}},
                    {"annotation","segment:"+std::to_string(i),i%2?"repeated/a":"repeated/b"}};
                edge.overlay=true;edge.infinite=i==2;mesh.edges.push_back(std::move(edge));
            }
            const auto reused=retained.with_appended_edges(count);
            require(reused.spatial_tree_build_count()==0&&reused.faces()==retained.faces(),
                "Appending annotation wires rebuilt material or changed face identity");
            for(int edit=0;edit<3;++edit) {
                for(std::size_t i=base.edges.size();i<mesh.edges.size();++i) {
                    for(auto& point:mesh.edges[i].points){point.x+=17.*edit;point.z-=.5*edit;}
                    mesh.edges[i].reference.owner_id="annotation-edit-"+std::to_string(edit);
                }
                const viewer::PickingIndex fresh(mesh,std::min(dynamic,base.edges.size()),dynamic);
                const viewer::PickingMetadata metadata(mesh,mesh,&reused,&reused);
                for(bool containers:{false,true})for(int ray=0;ray<24;++ray) {
                    const kernel::Vec3 origin{ray%8+.2+17.*edit,ray/8+.4,12.};
                    const kernel::Vec3 direction{ray%3?.0:.1,ray%5?.0:-.1,-1.};
                    require(reused.triangles(origin,direction)==fresh.triangles(origin,direction)&&
                        reused.edges(origin,direction,.05)==fresh.edges(origin,direction,.05),
                        "Annotation-only index changed conservative broad-phase candidates");
                    const auto expected=viewer::ordered_viewer_candidates(mesh,mesh,origin,direction,.05,true,containers,true);
                    require(viewer::ordered_viewer_candidates(mesh,mesh,origin,direction,.05,true,containers,true,
                        &reused,&reused,{},&metadata)==expected,
                        "Annotation-only index changed exact hits, identity or candidate order");
                    ++tail_comparisons;
                }
                for(const auto& origin:std::array<kernel::Vec3,2>{{{0,0,std::numeric_limits<double>::quiet_NaN()},
                        {std::numeric_limits<double>::infinity(),0,0}}})
                    require(reused.edges(origin,{0,0,-1},.05)==fresh.edges(origin,{0,0,-1},.05),
                        "Annotation-only index lost nonfinite-ray fallback");
            }
            require(retained.edges({.2,.4,12},{0,0,-1},.05)==original_edges,
                "Annotation-only index mutated its retained publication");
        }
    }
    std::cout<<"Picking annotation suffix: "<<tail_comparisons<<" exact candidate comparisons passed\n";
}

static void verify_smooth_silhouettes() {
    using namespace zima::viewer;
    // An irregular triangulation edge is not the outline: the interpolated
    // smooth-normal field crosses the triangle interior at x=0.
    for(float radius:{.001F,.02F,.1F,1.F,100.F}) {
        SmoothSilhouetteTriangle triangle{{QVector3D(-radius,0,0),QVector3D(radius,0,0),QVector3D(radius,radius,0)},
            {QVector3D(-1,0,1),QVector3D(1,0,1),QVector3D(1,0,1)}};
        for(float sign:{-1.F,1.F}) {
            const auto segment=smooth_silhouette_segment(triangle,{sign,0,0});
            require(segment.has_value(),"Smooth outline disappeared when view side reversed");
            for(const auto& p:*segment)
                require(std::abs(p.x())<radius*1e-6F&&p.y()>=0&&p.y()<=radius&&p.z()==0,
                    "Smooth silhouette followed a mesh edge instead of the normal-field zero");
        }
        require(!smooth_silhouette_segment(triangle,{0,0,1}),"Front-facing smooth triangle gained an outline");
        require(!smooth_silhouette_segment(triangle,{0,1,0}),"Tangent planar patch gained an internal stroke");
        triangle.normals={QVector3D(0,0,1),QVector3D(1,0,1),QVector3D(-1,0,1)};
        const auto vertex=smooth_silhouette_segment(triangle,{1,0,0});
        require(vertex&&((*vertex)[0]==triangle.points[0]||(*vertex)[1]==triangle.points[0]),
            "Outline through an exact native vertex is broken");
        triangle.normals={QVector3D(0,0,1),QVector3D(0,0,1),QVector3D(1,0,1)};
        const auto edge=smooth_silhouette_segment(triangle,{1,0,0});
        require(edge&&((*edge)[0]-(*edge)[1]).length()>radius,
            "An exactly tangent complete boundary was lost");
    }
    zima::kernel::ViewerMesh mesh;
    mesh.vertices={{-1,0,0},{1,0,0},{1,1,0}};mesh.triangles={0,1,9,0,1,2};
    mesh.triangle_references={{"invalid","face",{}},{"native","face",{}}};
    const auto shaded=shaded_triangle_vertices(mesh);
    require(smooth_silhouette_triangles(mesh,shaded).size()==1,
        "Invalid mesh triangles shifted the smooth shading buffer");
    mesh.triangle_references[1]={};
    require(smooth_silhouette_triangles(mesh,shaded).empty(),
        "Unreferenced faceted input lost its existing outline path");
}

static void verify_shading_group_reuse() {
    std::size_t cases{};
    std::size_t prefix_cases{};
    for(int reference_mode=0;reference_mode<6;++reference_mode)
    for(bool duplicate_vertices:{false,true})
    for(bool reverse:{false,true})
    for(bool invalid:{false,true})
    for(double translation:{0.,-1879.25,1.0e6}) {
        zima::kernel::ViewerMesh mesh;
        constexpr std::uint32_t count=24;
        for(std::uint32_t ring=0;ring<5;++ring)
            for(std::uint32_t angle=0;angle<count;++angle) {
                const double t=2*std::numbers::pi*angle/count;
                mesh.vertices.push_back({translation+(10+ring*.3)*std::cos(t),
                    -translation+(10+ring*.3)*std::sin(t),double(ring)});
            }
        for(std::uint32_t ring=0;ring<4;++ring)
            for(std::uint32_t angle=0;angle<count;++angle) {
                const auto a=ring*count+angle,b=ring*count+(angle+1)%count;
                mesh.triangles.insert(mesh.triangles.end(),{a,b,b+count,a,b+count,a+count});
                for(int half=0;half<2;++half)
                    mesh.triangle_references.push_back({"body",reference_mode==1?"face":
                        "face-"+std::to_string(angle/6),reference_mode==3?"occ-"+std::to_string(ring%2):"occ"});
            }
        if(reference_mode==0)mesh.triangle_references.clear();
        if(reference_mode==3)mesh.triangle_references.resize(mesh.triangle_references.size()-9);
        if(reference_mode>=4)for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
            // Alternating native owners and occurrences at shared vertices
            // must not reuse another face's normal. Invalid references keep
            // the independent unreferenced crease rule in the same packet.
            auto& face=mesh.triangle_references[i];
            face.owner_id=i%3==0?"neighbor":"body";
            face.instance_path=i%2==0?"occ-a":"occ-b";
            if(reference_mode==5&&i%7==0)face.semantic_key.clear();
        }
        if(duplicate_vertices) {
            auto shared=std::move(mesh.vertices);
            for(auto& index:mesh.triangles) {
                auto point=shared[index];
                // Distinct exact vertices can share the existing quantized
                // display-smoothing group. Keep that contract unchanged.
                if(mesh.vertices.size()%5==0)point.x+=1.0e-9;
                index=static_cast<std::uint32_t>(mesh.vertices.size());mesh.vertices.push_back(point);
            }
        }
        if(reverse)for(std::size_t t=0;t<mesh.triangles.size()/3;t+=3)
            std::swap(mesh.triangles[3*t+1],mesh.triangles[3*t+2]);
        if(invalid) {
            mesh.triangles.insert(mesh.triangles.begin()+6,{0,0,0,0,1,999999});
            if(!mesh.triangle_references.empty())mesh.triangle_references.insert(
                mesh.triangle_references.begin()+2,2,mesh.triangle_references.front());
            mesh.triangles.push_back(1); // Incomplete tail is ignored.
            mesh.vertices.push_back({std::numeric_limits<double>::quiet_NaN(),0,0}); // Unused.
        }
        const auto old=zima::test::reference_shaded_triangle_vertices(mesh);
        const auto now=zima::viewer::shaded_triangle_vertices(mesh);
        require(old.size()==now.size()&&(old.empty()||std::memcmp(old.data(),now.data(),old.size()*sizeof(float))==0),
            "Shading group reuse changed exact vertex/normal bytes");
        auto indexed=mesh;indexed.triangle_references.compact();
        const auto indexed_shading=zima::viewer::shaded_triangle_vertices(indexed);
        require(indexed_shading.size()==old.size()&&(old.empty()||std::memcmp(old.data(),indexed_shading.data(),old.size()*sizeof(float))==0),
            "Indexed face sharing changed exact vertex/normal bytes");
        const auto smooth=zima::viewer::smooth_silhouette_triangles(mesh,now);
        if(!invalid&&!smooth.empty()) {
            auto extended=mesh;
            extended.triangle_references.resize(extended.triangles.size()/3);
            const auto offset=static_cast<std::uint32_t>(extended.vertices.size());
            extended.vertices.insert(extended.vertices.end(),{{1,2,3},{4,5,6},{7,8,10}});
            extended.triangles.insert(extended.triangles.end(),{offset,offset+1,offset+2});
            extended.triangle_references.push_back({"appended","new-face","new-occurrence"});
            const auto reused=zima::viewer::shaded_triangle_vertices_with_prefix(extended,mesh,smooth);
            const auto fresh=zima::test::reference_shaded_triangle_vertices(extended);
            require(reused&&reused->size()==fresh.size()&&std::memcmp(reused->data(),fresh.data(),fresh.size()*sizeof(float))==0,
                "Curved/mirrored/duplicate-vertex shading prefix changed exact GPU bytes");
            ++prefix_cases;
        }
        ++cases;
    }
    for(const std::vector<std::uint32_t> indices : {
            std::vector<std::uint32_t>{}, {0}, {0,1}, {0,1,77}, {0,0,0}, {2,2,2,0,1,2,1,0,2}}) {
        zima::kernel::ViewerMesh mesh;
        mesh.vertices={{0,0,0},{1,0,0},{0,1,0},{std::numeric_limits<double>::quiet_NaN(),0,0}};
        mesh.triangles=indices;
        mesh.triangle_references.assign(3,{"body","face","occ"});
        const auto old=zima::test::reference_shaded_triangle_vertices(mesh);
        const auto now=zima::viewer::shaded_triangle_vertices(mesh);
        require(old.size()==now.size()&&(old.empty()||std::memcmp(old.data(),now.data(),old.size()*sizeof(float))==0),
            "Empty/invalid/degenerate shading adjacency changed exact vertex/normal bytes");
        ++cases;
    }
    const zima::kernel::ViewerMesh empty;
    for(double size:{.0001,.0005,.001}) {
        zima::kernel::ViewerMesh mesh;
        mesh.vertices={{0,0,0},{size,0,0},{0,size,0},{0,0,size}};
        for(int i=0;i<80;++i)mesh.triangles.insert(mesh.triangles.end(),{0,1,2,0,3,1,0,2,3,0,2,1});
        mesh.triangle_references.assign(mesh.triangles.size()/3,{"tiny-face","same-face","occ"});
        mesh.triangle_references.compact();
        const auto old=zima::test::reference_shaded_triangle_vertices(mesh);
        const auto now=zima::viewer::shaded_triangle_vertices(mesh);
        require(old.size()==now.size()&&std::memcmp(old.data(),now.data(),old.size()*sizeof(float))==0,
            "Tiny triangle fallback hemispheres changed exact shading bytes");++cases;
    }
    require(zima::viewer::shaded_triangle_vertices(empty).empty(),"Empty shading emitted vertices");
    std::cout<<"Shading group reuse: "<<cases<<" byte-exact matrix cases passed\n";
    std::cout<<"Shading prefix curved matrix: "<<prefix_cases<<" byte-exact cases passed\n";
}

static void verify_shading_prefix() {
    using namespace zima;
    kernel::ViewerMesh base;
    base.vertices={{0,0,0},{1,0,0},{0,1,.2},{0,-1,.3}};
    base.triangles={0,1,2,1,0,3};
    base.triangle_references.assign(2,{"body","face","first"});
    const auto shaded=viewer::shaded_triangle_vertices(base);
    const auto smooth=viewer::smooth_silhouette_triangles(base,shaded);
    std::size_t cases{};
    for(bool shared_vertices:{false,true})for(bool referenced:{false,true})
    for(bool reversed:{false,true})for(bool invalid_suffix:{false,true}) {
        auto mesh=base;
        const auto offset=shared_vertices?0U:static_cast<unsigned>(mesh.vertices.size());
        if(!shared_vertices)mesh.vertices.insert(mesh.vertices.end(),base.vertices.begin(),base.vertices.end());
        mesh.triangles.insert(mesh.triangles.end(),{offset,offset+1,offset+2,offset+1,offset,offset+3});
        if(reversed)std::swap(mesh.triangles[6],mesh.triangles[7]);
        mesh.triangle_references.insert(mesh.triangle_references.end(),2,
            referenced?kernel::FaceReference{"body","face","second"}:kernel::FaceReference{});
        if(invalid_suffix){mesh.triangles.insert(mesh.triangles.end(),{0,999,1});mesh.triangles.push_back(1);}
        const auto reused=viewer::shaded_triangle_vertices_with_prefix(mesh,base,smooth);
        const auto fresh=test::reference_shaded_triangle_vertices(mesh);
        require(reused&&reused->size()==fresh.size()&&std::memcmp(reused->data(),fresh.data(),fresh.size()*sizeof(float))==0,
            "Independent shading suffix changed exact GPU bytes");
        ++cases;
    }
    for(int missing_mode=0;missing_mode<4;++missing_mode)for(bool shared_vertices:{false,true})
    for(bool referenced:{false,true}) {
        auto mixed=base;mixed.triangle_references[0]={};
        if(missing_mode==1)mixed.triangles.insert(mixed.triangles.end(),{0,0,0});
        if(missing_mode==2)mixed.triangles.insert(mixed.triangles.end(),{0,99,1});
        if(missing_mode==3)mixed.triangles.insert(mixed.triangles.end(),{1,0,2});
        const auto mixed_shading=viewer::shaded_triangle_vertices(mixed);
        const auto mixed_smooth=viewer::smooth_silhouette_triangles(mixed,mixed_shading);
        auto mesh=mixed;
        const auto offset=shared_vertices?0U:static_cast<unsigned>(mesh.vertices.size());
        if(!shared_vertices)mesh.vertices.insert(mesh.vertices.end(),base.vertices.begin(),base.vertices.end());
        mesh.triangle_references.resize(mesh.triangles.size()/3);
        mesh.triangles.insert(mesh.triangles.end(),{offset,offset+3,offset+2});
        mesh.triangle_references.push_back(referenced?kernel::FaceReference{"body","face","second"}:kernel::FaceReference{});
        const auto reused=viewer::shaded_triangle_vertices_with_prefix(mesh,mixed,mixed_smooth);
        const auto fresh=test::reference_shaded_triangle_vertices(mesh);
        require(reused&&reused->size()==fresh.size()&&std::memcmp(reused->data(),fresh.data(),fresh.size()*sizeof(float))==0,
            "Mixed referenced/faceted prefix changed exact GPU bytes");
        ++cases;
    }
    auto extended=base;extended.triangles.insert(extended.triangles.end(),{0,1,3});
    extended.triangle_references.push_back({"body","face","second"});
    const auto reject=[&](auto mesh,const auto& previous,const auto& cache) {
        require(!viewer::shaded_triangle_vertices_with_prefix(mesh,previous,cache),
            "Changed shading input incorrectly reused a retained prefix");++cases;
    };
    auto changed=extended;changed.vertices[0].x=-0.;reject(changed,base,smooth);
    changed=extended;changed.vertices[1].z=.01;reject(changed,base,smooth);
    changed=extended;std::swap(changed.triangles[0],changed.triangles[1]);reject(changed,base,smooth);
    changed=extended;changed.triangle_references[0].instance_path="different";reject(changed,base,smooth);
    changed=extended;changed.triangle_references.back()=base.triangle_references.front();reject(changed,base,smooth);
    changed=extended;changed.triangle_references[0]={};reject(changed,base,smooth);
    reject(base,base,smooth);
    auto cache=smooth;cache.pop_back();reject(extended,base,cache);
    cache=smooth;cache[0].source_triangle=1;reject(extended,base,cache);
    auto unreferenced=base;unreferenced.triangle_references.clear();
    const auto unreferenced_shading=viewer::shaded_triangle_vertices(unreferenced);
    const auto unreferenced_smooth=viewer::smooth_silhouette_triangles(unreferenced,unreferenced_shading);
    reject(extended,unreferenced,unreferenced_smooth);
    std::cout<<"Shading prefix: "<<cases<<" exact reuse/invalidation cases passed\n";
}

int main() {
    if(const auto* file=std::getenv("ZIMA_VERIFY_FLEXIBLE_SHADING_FILE")) {
        try {
            using namespace zima;
            std::vector<kernel::BodyResult> boundaries;
            auto part=document::PartDocument::load(std::filesystem::u8path(file),&boundaries);
            require(!boundaries.empty()&&!part.flexibility.empty(),"Flexible shading fixture lacks native geometry or definition");
            document::DocumentSession session(std::move(part),std::move(boundaries));
            document::PreparedBodyFlexibility motion(session,session.document().flexibility.front());
            for(double value:{-25.,-12.,0.,9.,25.,0.}) {
                require(motion.move_to(value).valid,"Flexible shading fixture rejected its legal coordinate");
                const auto& mesh=motion.mesh();const auto begin=std::chrono::steady_clock::now();
                const auto old=test::reference_shaded_triangle_vertices(mesh);
                const auto middle=std::chrono::steady_clock::now();
                const auto current=viewer::shaded_triangle_vertices(mesh);
                const auto end=std::chrono::steady_clock::now();
                for(std::size_t i=0;i<std::min(old.size(),current.size());++i)if(std::memcmp(&old[i],&current[i],sizeof(float))) {
                    std::cerr<<"Shading first difference float="<<i<<" corner="<<i/6<<" component="<<i%6<<" old="<<old[i]<<" new="<<current[i]<<std::endl;break;
                }
                require(old.size()==current.size()&&std::memcmp(old.data(),current.data(),old.size()*sizeof(float))==0,
                    "Deformed shading changed exact GPU vertex/normal bytes");
                std::cout<<"Flexible shading coordinate="<<value<<" vertices="<<mesh.vertices.size()
                    <<" triangles="<<mesh.triangle_references.size()<<" records="<<mesh.triangle_references.record_count()
                    <<" first_key_bytes="<<mesh.triangle_references.front().semantic_key.size()
                    <<" reference_ms="<<std::chrono::duration<double,std::milli>(middle-begin).count()
                    <<" candidate_ms="<<std::chrono::duration<double,std::milli>(end-middle).count()<<std::endl;
            }
            verify_shading_group_reuse();return 0;
        }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    if(std::getenv("ZIMA_VERIFY_VISIBLE_REFERENCE_PICKING")) {
        try {verify_visible_reference_picking();return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    if(std::getenv("ZIMA_VERIFY_PICKING_REGION_CONTRACT")) {
        try {verify_picking_acceleration();verify_face_region_picking();return 0;}
        catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    }
    try {
        verify_reference_face_packet();
        verify_assembly_shading();
        verify_assembly_midpoints();
        verify_face_membership();
        {
            using namespace zima;using namespace viewer;
            const auto split=[](const std::string& owner,const std::string& key,int fragment) {
                const auto parent=std::to_string(owner.size())+":"+owner+std::to_string(key.size())+":"+key+"0:";
                return "boolean:subtract:split-face:from:"+std::to_string(parent.size())+":"+parent+":boundary:"+std::to_string(fragment);
            };
            kernel::ViewerMesh mesh;mesh.vertices={{0,0,0},{1,0,0},{0,1,0}};
            const std::string source="native:face:with-a-long-stable-identifier";
            const std::string fragment=split("part",source,1),nested=split("cut",fragment,2);
            const std::array keys{source,fragment,nested,std::string("plane"),std::string("origin:plane:xy"),std::string("boolean:malformed")};
            for(const auto path:{"","8:assembly4:part","8:assembly5:other"})
                for(std::size_t k=0;k<keys.size();++k)for(int repeat=0;repeat<9;++repeat) {
                    mesh.triangles.insert(mesh.triangles.end(),{0,1,2});
                    mesh.triangle_references.push_back({k==1?"cut":k==2?"later":"part",keys[k],path});
                }
            mesh.original_references={mesh.vertices,mesh.triangles,mesh.triangle_references};
            mesh.original_references.triangles.insert(mesh.original_references.triangles.end(),{0,1,2});
            mesh.original_references.triangle_references.push_back({"original-only",source,{}});
            mesh.original_references.triangle_references.push_back({"invalid-tail",source,{}});
            std::vector<std::set<EdgeKey>> requests{{},{{"unrelated-origin","origin:plane:xy",{}}},
                {{"original-only",source,{}},{"invalid-tail",source,{}}}};
            for(std::size_t i=0;i<mesh.triangle_references.size();i+=9) {
                const auto& face=mesh.triangle_references[i];
                requests.push_back({{face.owner_id,face.semantic_key,face.instance_path},
                    {"part",source,"8:assembly4:part"},{"missing","absent",{}}});
            }
            for(const bool stale:{false,true})for(const bool reverse:{false,true}) {
                std::vector<ViewerCandidate> confirmations;
                for(std::size_t i:{9u,18u,63u,117u}) {
                    const auto& face=mesh.triangle_references[i];
                    confirmations.push_back({CandidateKind::Face,0,i,face.owner_id,face.semantic_key,
                        stale?"missing-occurrence":face.instance_path,CandidateGeometry::Display});
                }
                if(reverse)std::ranges::reverse(confirmations);
                for(const auto& refs:requests)
                    require(inspected_face_candidates(mesh,refs,confirmations)==
                        test::inspected_face_candidates_reference(mesh,refs,confirmations),
                        "Inspection lookup changed ordered fragments, ancestry, occurrence or stale-confirmation behavior");
            }
            std::cout<<"Inspection lookup: "<<requests.size()*4<<" full-oracle comparisons passed\n";
        }
        verify_picking_acceleration();
        verify_visible_reference_picking();
        verify_picking_tree_reuse();
        verify_face_region_picking();
        verify_adaptive_picking_sizes();
        verify_infinite_reference_viewport();
        verify_treatment_surface_selection();
        verify_smooth_silhouettes();
        verify_shading_group_reuse();
        verify_shading_prefix();
        {
            using namespace zima::kernel;
            using namespace zima::viewer;
            ViewerMesh mesh;
            mesh.vertices={{-1,-1,5},{1,-1,5},{0,1,5}};mesh.triangles={0,1,2};
            mesh.triangle_references={{"restore",solid_state_child_key("source","face"),"active"}};
            mesh.axes.push_back({{0,0,5},{0,1,0},10,{"restore",solid_state_child_key("source","axis:primary"),"active"}});
            mesh.original_references.axes=mesh.axes;
            mesh.original_references.axes.push_back({{20,0,5},{0,1,0},10,{"source","axis:primary","active"}});
            mesh.original_references.axes.push_back({{40,0,5},{0,1,0},10,{"straight",solid_state_child_key("source","axis:primary"),"active"}});
            mesh.original_references.axes.push_back({{60,0,5},{0,1,0},10,{"source","axis:primary","passive"}});
            mesh.points.push_back({{0,0,5},{"restore",solid_state_child_key("source","vertex"),"active"},{},false});
            mesh.triangle_references.compact();
            const auto prior_faces=mesh.triangle_references;
            associate_solid_state_display(mesh);
            require(mesh.triangle_references.indexed()&&
                std::as_const(mesh.triangle_references).front().display_owner_id=="source"&&
                prior_faces.front().display_owner_id.empty(),
                "State ancestry must update indexed records without changing the prior snapshot");
            ViewerMesh ordinary;ordinary.triangle_references.append_repeated(64,{"source","face","active"});
            const auto ordinary_faces=ordinary.triangle_references;
            associate_solid_state_display(ordinary);
            require(ordinary.triangle_references.storage_identity()==ordinary_faces.storage_identity(),
                "Ordinary display association must retain unchanged shared reference storage");
            require(mesh.points.front().display_owner_id.empty(),"State topology vertex recolours with its whole container");
            const auto axes=[&](double x){return filter_candidates(ordered_viewer_candidates(mesh,{x,0,0},{0,0,1},.1),{CandidateKind::Axis});};
            const auto current=axes(0);
            require(!current.empty()&&std::ranges::all_of(current,[](const auto& axis){return axis.owner_id=="restore";}),
                "Common picker offers a different state at the visible axis");
            require(axes(20).empty()&&axes(40).empty(),"Hidden authored or previous-state axis remains pickable");
            require(axes(60).size()==1&&axes(60).front().instance_path=="passive","State axis policy affected another occurrence");
            mesh.original_references.vertices=mesh.vertices;
            mesh.original_references.triangles=mesh.triangles;
            mesh.original_references.triangle_references=mesh.triangle_references;
            for(int i=1;i<=3;++i) {
                const double x=i*20.;const auto offset=static_cast<std::uint32_t>(mesh.original_references.vertices.size());
                mesh.original_references.vertices.insert(mesh.original_references.vertices.end(),{{x-1,-1,5},{x+1,-1,5},{x,1,5}});
                mesh.original_references.triangles.insert(mesh.original_references.triangles.end(),{offset,offset+1,offset+2});
                const std::string owner=i==2?"straight":"source",path=i==3?"passive":"active";
                const auto key=[&](const char* value){return i==2?solid_state_child_key("source",value):std::string(value);};
                mesh.original_references.triangle_references.push_back({owner,key("face"),path});
                ViewerEdge edge;edge.reference={owner,key("edge"),path};edge.points={{x,-1,5},{x,1,5}};mesh.original_references.edges.push_back(edge);
                mesh.original_references.points.push_back({{x,0,5},{owner,key("vertex"),path},{},false});
            }
            const auto topology=[&](double x){return filter_candidates(ordered_viewer_candidates(mesh,{x,0,0},{0,0,1},.1),{CandidateKind::Face,CandidateKind::Edge,CandidateKind::Vertex});};
            require(!topology(0).empty(),"Current solid-state topology is not offered");
            require(topology(20).empty()&&topology(40).empty(),"Common picker offers phantom source or previous-state topology");
            require(!topology(60).empty(),"Solid-state topology policy affected another occurrence");
        }
        {
            using namespace zima::kernel;
            ViewerEdge edge;edge.reference={"transition","junction",{}};
            edge.points={{0,0,0},{0,0,100}};
            FaceReference panel{"transition","transition:authored-panel:0",{}},bend{"transition","transition:authored-bend:0",{}};
            panel.sheet_role=bend.sheet_role=SheetFaceRole::SideA;
            edge.edge_treatment_side_references={panel,bend};
            edge.edge_treatment_side_directions={{{1,0,0},{1,0,0}},{{-1,0,0},{-1,0,0}}};
            require(smooth_transition_junction(edge),"Smooth outer junction remains visible");
            require(!zima::viewer::candidate_uses_original_container_wire_edge(
                {zima::viewer::CandidateKind::Container,0,0,"transition"},edge),"Container highlights smooth junction");
            for(auto& ref:edge.edge_treatment_side_references)ref.sheet_role=SheetFaceRole::SideB;
            require(smooth_transition_junction(edge),"Smooth inner junction remains visible");
            edge.edge_treatment_side_directions[1][1]={0,1,0};
            require(!smooth_transition_junction(edge),"Sharp crease hidden");
            edge.edge_treatment_side_directions[1][1]={-1,0,0};
            edge.edge_treatment_side_references[1].sheet_role=SheetFaceRole::ThicknessFace;
            require(!smooth_transition_junction(edge),"Thickness border hidden");
            edge.edge_treatment_side_references[1]=panel;
            require(!smooth_transition_junction(edge),"Repeated reference treated as a junction");
            edge.edge_treatment_side_references[0]=panel;edge.edge_treatment_side_references[1].semantic_key="transition:authored-panel:1";
            require(smooth_transition_junction(edge),"Coplanar transition panel seam remains visible");
        }

        {
            using namespace zima::viewer;
            const std::vector<std::pair<ViewerCandidate, SelectionFilter>> examples{
                {{CandidateKind::Face,0,0,"part","face"},SelectionFilter::Faces},
                {{CandidateKind::Plane,0,0,"datum","plane"},SelectionFilter::Planes},
                {{CandidateKind::Plane,0,0,"origin","origin:plane:xy"},SelectionFilter::Planes},
                {{CandidateKind::Axis,0,0,"datum","axis"},SelectionFilter::Axes},
                {{CandidateKind::SketchAxis,0,0,"sketch","sketch_axis:x"},SelectionFilter::Axes},
                {{CandidateKind::Vertex,0,0,"part","vertex"},SelectionFilter::Points},
                {{CandidateKind::SketchPoint,0,0,"sketch","point:one"},SelectionFilter::Points},
                {{CandidateKind::SketchExternalReference,0,0,"sketch","external_point:one"},SelectionFilter::Points},
                {{CandidateKind::Edge,0,0,"part","edge"},SelectionFilter::Curves},
                {{CandidateKind::SketchSegment,0,0,"sketch","segment:one"},SelectionFilter::Curves},
                {{CandidateKind::SketchCurve,0,0,"sketch","circle:one"},SelectionFilter::Curves},
                {{CandidateKind::SketchExternalReference,0,0,"sketch","external:one"},SelectionFilter::Curves},
                {{CandidateKind::SketchTrimPiece,0,0,"sketch","trim_piece:one"},SelectionFilter::Curves}};
            for(const auto& [candidate,expected]:examples) {
                require(matches_selection_filter(candidate,SelectionFilter::All),"All rejected a candidate");
                for(const auto filter:{SelectionFilter::Faces,SelectionFilter::Planes,SelectionFilter::Axes,
                        SelectionFilter::Points,SelectionFilter::Curves,SelectionFilter::Origins})
                    require(matches_selection_filter(candidate,filter)==(filter==expected),
                        "User filter classified a reference as the wrong entity type");
            }
            const ViewerCandidate origin{CandidateKind::Vertex,0,0,"origin","origin:point","a/b"};
            require(matches_selection_filter(origin,SelectionFilter::Origins)&&
                matches_selection_filter(origin,SelectionFilter::Points)&&
                !matches_selection_filter(origin,SelectionFilter::Axes),"Origin point filter is incorrect");
            for(const auto kind:{CandidateKind::Occurrence,CandidateKind::Container,CandidateKind::Dimension,
                    CandidateKind::SketchConstraint,CandidateKind::SketchText,CandidateKind::TemplateRegion,
                    CandidateKind::TemplateImage}) {
                ViewerCandidate candidate;candidate.kind=kind;
                for(const auto filter:{SelectionFilter::Faces,SelectionFilter::Planes,SelectionFilter::Axes,
                        SelectionFilter::Points,SelectionFilter::Curves,SelectionFilter::Origins})
                    require(!matches_selection_filter(candidate,filter),"Non-reference bypassed a type filter");
            }
        }
        {
            zima::kernel::ViewerMesh imported;
            imported.vertices={{-2,-2,2},{2,-2,2},{0,2,2}, {-2,-2,5},{2,-2,5},{0,2,5}};
            imported.triangles={0,1,2,3,4,5};
            imported.triangle_references={{"","","front"},{"rear-body","rear-face","rear"}};
            const auto all=zima::viewer::ordered_viewer_candidates(imported,{0,0,0},{0,0,1},.001);
            const auto occurrences=zima::viewer::filter_candidates(all,{zima::viewer::CandidateKind::Occurrence});
            require(occurrences.size()==2&&occurrences[0].instance_path=="front"&&occurrences[1].instance_path=="rear",
                "Unreferenced front surface disappeared or offered the rear occurrence first");
            for(const auto& c:all)require(c.instance_path!="front"||c.kind==zima::viewer::CandidateKind::Occurrence,
                "Unreferenced display geometry became a persistent topology candidate");
            require(zima::viewer::occurrence_candidate(imported,"front").has_value(),
                "Tree confirmation cannot resolve an occurrence without topology references");
        }
        {
            zima::kernel::ViewerMesh copy;copy.vertices={{-1,-1,5},{1,-1,5},{0,1,5}};copy.triangles={0,1,2};
            copy.triangle_references={{"copy","container:display",{}}};
            const auto candidates=zima::viewer::ordered_viewer_candidates(copy,{0,0,0},{0,0,1},0.01);
            bool container=false;
            for(const auto& candidate:candidates) {
                require(candidate.kind!=zima::viewer::CandidateKind::Face,"Whole-body display marker became a topology reference");
                if(candidate.kind==zima::viewer::CandidateKind::Container&&candidate.owner_id=="copy") {
                    container=true;zima::kernel::ViewerEdge edge;edge.reference={"copy","source-edge",{}};
                    require(!zima::viewer::candidate_uses_original_container_wire_edge(candidate,edge),"Boolean copy highlights untrimmed source edges");
                }
            }
            require(container,"Boolean copy has no View container candidate");
        }
        {
            // Sheet state operations own the derived topology used by exact
            // references, but ordinary View selection passes through to the
            // authored feature. Tree selection can still address the state
            // history row by its true owner.
            zima::kernel::ViewerMesh state;
            state.vertices={{-1,-1,5},{1,-1,5},{0,1,5}};
            state.triangles={0,1,2};
            zima::kernel::FaceReference face{
                "unbend","sheet-state:from:bend:side",{}};
            face.display_owner_id="bend";
            state.triangle_references={face};
            zima::kernel::ViewerEdge edge;
            edge.points={{-1,-1,5},{1,-1,5}};
            edge.reference={"unbend","sheet-state:from:bend:edge",{},"bend"};
            edge.display_owner_id="bend";
            state.edges.push_back(edge);
            const auto offered=zima::viewer::ordered_viewer_candidates(
                state,{0,0,0},{0,0,1},.01);
            const auto containers=zima::viewer::filter_candidates(offered,
                {zima::viewer::CandidateKind::Container});
            const auto faces=zima::viewer::filter_candidates(offered,
                {zima::viewer::CandidateKind::Face});
            require(containers.size()==1&&containers.front().owner_id=="bend"&&
                    faces.size()==1&&faces.front().owner_id=="unbend",
                "Sheet state did not separate ordinary Container selection from exact topology identity");
            require(zima::viewer::container_candidate(state,"unbend").has_value(),
                "Sheet state history row cannot still be selected from Tree");
            require(zima::viewer::candidate_recolors_wire_edge(containers.front(),edge),
                "Original sheet feature does not highlight its transformed wire");

            auto generated=state;
            generated.triangle_references.front().display_owner_id.clear();
            const auto generated_containers=zima::viewer::filter_candidates(
                zima::viewer::ordered_viewer_candidates(generated,
                    {0,0,0},{0,0,1},.01),
                {zima::viewer::CandidateKind::Container});
            require(generated_containers.empty(),
                "State-only helper topology became selectable as Unbend/Bend Back");
        }
        {
            // A compound sheet transition retains its exact panel material
            // region for sheet operations and references. Its visible skin is
            // nevertheless ordinary selection for the one authored feature.
            zima::kernel::ViewerMesh transition;
            transition.vertices={{-1,-1,5},{1,-1,5},{0,1,5}};
            transition.triangles={0,1,2};
            zima::kernel::FaceReference face{
                "transition","transition:panel-face",{}};
            face.sheet_owner="transition:panel:0";
            face.sheet_role=zima::kernel::SheetFaceRole::SideA;
            face.display_owner_id="transition";
            transition.triangle_references={face};
            const auto offered=zima::viewer::ordered_viewer_candidates(
                transition,{0,0,0},{0,0,1},.01);
            const auto containers=zima::viewer::filter_candidates(offered,
                {zima::viewer::CandidateKind::Container});
            const auto faces=zima::viewer::filter_candidates(offered,
                {zima::viewer::CandidateKind::Face});
            require(containers.size()==1&&containers.front().owner_id=="transition"&&
                    faces.size()==1&&faces.front().owner_id=="transition"&&
                    transition.triangle_references.front().sheet_owner=="transition:panel:0",
                "Compound sheet selection lost its feature owner or exact material region");
        }
        {
            // A planar quad touches a shallow sloping face. Smoothing across
            // that CAD edge used to reveal a diagonal across the planar quad.
            zima::kernel::ViewerMesh shading_mesh;
            shading_mesh.vertices = {{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}, {0,-1,0.2}};
            shading_mesh.triangles = {0,1,2, 0,2,3, 0,4,1};
            shading_mesh.triangle_references = {{"body","plane","a"},
                {"body","plane","a"}, {"body","slope","a"}};
            const auto require_planar = [&](const auto& vertices) {
                for (std::size_t corner = 0; corner < 6; ++corner) {
                    require(std::abs(vertices[corner*6+3]) < 1e-6 &&
                            std::abs(vertices[corner*6+4]) < 1e-6 &&
                            std::abs(std::abs(vertices[corner*6+5])-1) < 1e-6,
                        "Shading bends a planar CAD face across its triangulation");
                }
            };
            require_planar(zima::viewer::shaded_triangle_vertices(shading_mesh));
            shading_mesh.triangle_references[2] = {"body","plane","b"};
            require_planar(zima::viewer::shaded_triangle_vertices(shading_mesh));
            shading_mesh.triangle_references[2] = {"body","plane","a"};
            const auto smooth = zima::viewer::shaded_triangle_vertices(shading_mesh);
            require(smooth[4] > 0.01F && smooth[4] < 0.2F,
                "Curved triangles belonging to one face no longer shade smoothly");
            shading_mesh.triangle_references[2] = {"body","slope","a"};
            // Calculated result meshes deliberately omit selectable owners and
            // keep separate vertex indices on either side of each CAD edge.
            shading_mesh.vertices.push_back(shading_mesh.vertices[0]);
            shading_mesh.vertices.push_back(shading_mesh.vertices[1]);
            shading_mesh.triangles[6] = 5;
            shading_mesh.triangles[8] = 6;
            shading_mesh.triangle_references.clear();
            require_planar(zima::viewer::shaded_triangle_vertices(shading_mesh));
            zima::kernel::ViewerMesh curved_result;
            curved_result.vertices = {{0,0,0}, {1,0,0}, {0,1,0}, {0,-1,0.2}};
            curved_result.triangles = {0,1,2, 0,3,1};
            require(zima::viewer::shaded_triangle_vertices(curved_result)[4] > 0.01F,
                "Unselectable curved result mesh lost smooth shading within a face");
            std::swap(shading_mesh.triangles[1], shading_mesh.triangles[2]);
            require_planar(zima::viewer::shaded_triangle_vertices(shading_mesh));
        }
        {
            zima::kernel::ViewerMesh fan;
            fan.vertices={{0,0,0},{1,0,0},{0,1,0},{-1,0,.25},{.8,.2,0}};
            fan.triangles={0,1,2,0,2,3};
            fan.triangle_references={{"fillet","patch","occurrence"},{"fillet","patch","occurrence"}};
            const auto coarse=zima::viewer::shaded_triangle_vertices(fan);
            fan.triangles={0,1,4,0,4,2,0,2,3};
            fan.triangle_references.push_back(fan.triangle_references[0]);
            const auto refined=zima::viewer::shaded_triangle_vertices(fan);
            for(const auto component:{3,4,5})require(std::abs(coarse[component]-refined[component])<1e-6,
                "Unequal tessellation fan subdivision creates a false shading ridge");
            require(coarse[3]>.05F&&coarse[5]>.9F,"Curved fan was flattened instead of smoothed");
            // The two sheets at a sharp trailing edge share the same face
            // reference and seam position, but have disjoint UV vertices.
            fan.vertices={{0,0,0},{0,0,4},{-1,.15,0},{0,0,0},{0,0,4},{-1,-.15,0}};
            fan.triangles={0,1,2,3,5,4};
            fan.triangle_references.resize(2);
            const auto tip=zima::viewer::shaded_triangle_vertices(fan);
            require(tip[4]<-.97F&&tip[22]>.97F&&tip[3]<-.14F&&tip[21]<-.14F,
                "Same-face sharp edge blended upper and lower skin normals");
            fan.vertices={{0,0,0},{1,0,0},{0,1,0},{0,-.5,.8660254037844386}};
            fan.triangles={0,1,2,0,3,1};
            fan.triangle_references.resize(2);
            const auto radius=zima::viewer::shaded_triangle_vertices(fan);
            for(const auto component:{3,4,5})require(std::abs(radius[component]-radius[18+component])<1e-6,
                "Coarse same-face radius fan has triangle-dependent normals at its shared vertex");
            require(radius[4]>.4F&&radius[5]>.8F,"Small radius was left with flat triangle shading");
            fan.triangle_references[1].semantic_key="different-face";
            const auto sharp=zima::viewer::shaded_triangle_vertices(fan);
            require(std::abs(sharp[4])<1e-6&&sharp[22]>.8F,
                "Radius fan smoothing crossed an actual distinct CAD face boundary");
        }
        {
            zima::kernel::ViewerEdge line;line.reference={"sweep","centerline:from:source-segment",{}};
            line.overlay=true;line.construction=true;line.dash_dot=true;
            zima::viewer::ViewerCandidate axis;axis.kind=zima::viewer::CandidateKind::Axis;
            axis.owner_id="sweep";axis.semantic_key=line.reference.semantic_key;
            require(zima::viewer::candidate_recolors_wire_edge(axis,line),"Axis selection does not highlight its Sweep centerline");
            axis.semantic_key="centerline:from:another-segment";
            require(!zima::viewer::candidate_recolors_wire_edge(axis,line),"Axis selection highlights another Sweep segment");
            line.display_owner_id="sweep";
            axis.kind=zima::viewer::CandidateKind::Container;axis.semantic_key.clear();
            require(zima::viewer::candidate_recolors_wire_edge(axis,line),"Sweep selection omits its centerline");
            axis.semantic_key="solid";
            require(zima::viewer::candidate_recolors_wire_edge(axis,line),"Original-solid selection omits its centerline");
            axis.instance_path="other-occurrence";
            require(!zima::viewer::candidate_recolors_wire_edge(axis,line),"Sweep highlights another occurrence's centerline");
        }
        for(const auto* member:{"segment:source","arc:source","placement-evaluated:arc:source","curve:segment:a:b","curve:rounding:b"}) {
            zima::kernel::ViewerEdge edge;edge.reference={"owned-path",member,"occurrence"};edge.display_owner_id="sweep";
            std::string key=member;if(key.starts_with("placement-evaluated:"))key.erase(0,std::string("placement-evaluated:").size());
            zima::viewer::ViewerCandidate axis;axis.kind=zima::viewer::CandidateKind::Axis;axis.owner_id="sweep";
            axis.instance_path="occurrence";axis.semantic_key="centerline:from:"+(key.starts_with("curve:")?key:std::string("source"));
            const auto source=zima::viewer::sweep_axis_route_source(axis,{edge});
            require(source&&source->owner_id=="owned-path"&&source->semantic_key==key&&source->instance_path==axis.instance_path,
                "Sweep axis whole-route offer lost its authored segment or occurrence");
            axis.instance_path="other";
            require(!zima::viewer::sweep_axis_route_source(axis,{edge}),"Sweep axis route crossed occurrences");
            axis.instance_path="occurrence";axis.owner_id="other-sweep";
            require(!zima::viewer::sweep_axis_route_source(axis,{edge}),"Sweep axis route crossed feature ownership");
        }
        zima::kernel::ViewerMesh mesh;
        mesh.vertices = {
            {-1.0, -1.0, 5.0}, {1.0, -1.0, 5.0}, {0.0, 1.0, 5.0},
            {-1.0, -1.0, 6.0}, {1.0, -1.0, 6.0}, {0.0, 1.0, 6.0},
            {-1.0, -1.0, 10.0}, {1.0, -1.0, 10.0}, {0.0, 1.0, 10.0},
        };
        mesh.triangles = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        mesh.triangle_references = {
            {"front-container", "z_max"},
            {"front-container", "z_max"},
            {"back-container", "z_max"},
        };
        const auto candidates = zima::viewer::ordered_ray_candidates(
            mesh, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0});
        require(candidates.size() == 2,
                "Ray did not deduplicate triangles into two face candidates");
        require(candidates[0].triangle == 0 && candidates[1].triangle == 2,
                "Candidates are not ordered front to back");
        require(candidates[0].reference.owner_id == "front-container" &&
                    candidates[1].reference.owner_id == "back-container",
                "Picking lost persisted face owners");
        require(zima::viewer::next_candidate_index(0, candidates.size()) == 1 &&
                    zima::viewer::next_candidate_index(1, candidates.size()) == 0,
                "RMB candidate cycling does not wrap in the same ordered list");
        const auto miss = zima::viewer::ordered_ray_candidates(
            mesh, {5.0, 5.0, 0.0}, {0.0, 0.0, 1.0});
        require(miss.empty(), "Ray miss returned a candidate");
        mesh.edges = {
            {{{-1.0, 0.0, 5.0}, {1.0, 0.0, 5.0}}, {"front", "edge-a"}},
            {{{-1.0, 0.0, 10.0}, {1.0, 0.0, 10.0}}, {"back", "edge-b"}},
            {{{-1.0, 0.0, 7.0}, {1.0, 0.0, 7.0}}, {}},
        };
        const auto edges = zima::viewer::ordered_edge_candidates(
            mesh, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        require(edges.size() == 2 && edges[0].reference.owner_id == "front" &&
                    edges[1].reference.owner_id == "back",
                "Edge candidates do not use stable owners in depth order");
        require(mesh.edges.size() == 3,
                "Viewer packet did not retain an unowned display-only result edge");
        {
            zima::kernel::ViewerMesh rounded_wire;
            rounded_wire.edges.push_back({
                {{-2.0,0.0,5.0},{-1.0,0.0,6.0},
                 {1.0,0.0,6.0},{2.0,0.0,5.0}},
                {"fillet","fillet:boundary"}});
            const auto first_segment=zima::viewer::ordered_edge_candidates(
                rounded_wire,{-1.5,0.0,0.0},{0.0,0.0,1.0},0.01);
            const auto last_segment=zima::viewer::ordered_edge_candidates(
                rounded_wire,{1.5,0.0,0.0},{0.0,0.0,1.0},0.01);
            require(first_segment.size()==1&&last_segment.size()==1&&
                    first_segment.front().edge==0&&
                    last_segment.front().edge==0&&
                    first_segment.front().reference==
                        last_segment.front().reference,
                "Rounded boundary chords became separate selectable edges");
        }
        const zima::kernel::ViewerEdge first_occurrence_wire{
            {{-1.0, 0.0, 5.0}, {1.0, 0.0, 5.0}},
            {{}, {}, "5:first"}};
        const zima::kernel::ViewerEdge second_occurrence_wire{
            {{-1.0, 0.0, 10.0}, {1.0, 0.0, 10.0}},
            {{}, {}, "6:second"}};
        const zima::viewer::ViewerCandidate first_occurrence{
            zima::viewer::CandidateKind::Occurrence, 0.0, 0, {}, {},
            "5:first", zima::viewer::CandidateGeometry::Display};
        const zima::viewer::ViewerCandidate local_part_body{
            zima::viewer::CandidateKind::Occurrence, 0.0, 0, {}, {}, {},
            zima::viewer::CandidateGeometry::Display};
        require(zima::viewer::candidate_recolors_wire_edge(
                    first_occurrence, first_occurrence_wire) &&
                    !zima::viewer::candidate_recolors_wire_edge(
                        first_occurrence, second_occurrence_wire),
                "Assembly body selection did not recolour only its existing "
                "occurrence wire");
        require(zima::viewer::candidate_recolors_wire_edge(
                    local_part_body, first_occurrence_wire) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        local_part_body, second_occurrence_wire),
                "Part Body Tree selection did not recolour its existing full wire");
        {
            auto child=first_occurrence_wire;child.reference.instance_path="5:first3:sub4:part";
            auto sibling=child;sibling.reference.instance_path="6:second3:sub4:part";
            require(zima::viewer::candidate_recolors_wire_edge(first_occurrence,child)&&
                !zima::viewer::candidate_recolors_wire_edge(first_occurrence,sibling),
                "Parent selection did not highlight exactly its descendant occurrence wires");
            zima::kernel::ViewerMesh nested;
            nested.triangle_references={{"","","5:first3:sub4:part"}};
            for(const auto& path:{"5:first3:sub4:part","5:first3:sub","5:first"}) {
                const auto selected=zima::viewer::occurrence_candidate(nested,path);
                require(selected&&selected->instance_path==path,
                    "Repeated parent selection cannot resolve descendants of a subassembly");
            }
        }
        const zima::kernel::ViewerEdge sketch_wire{
            {{-1.0, 0.0, 7.0}, {1.0, 0.0, 7.0}},
            {"sketch", "segment:profile", {}}};
        require(!zima::viewer::candidate_recolors_wire_edge(
                    local_part_body, sketch_wire),
                "Part Body Tree selection also recoloured Sketch geometry");
        zima::kernel::ViewerMesh cosmetic_thread_mesh;
        for(const auto* key:{"render:marker:0","fem:mark:0"}) {
            zima::kernel::ViewerMesh markers;
            zima::kernel::ViewerEdge marker{{{-2,0,0},{2,0,0}},{"scene-object",key,{}}};
            marker.overlay=true;marker.display_owner_id="scene-object";markers.edges.push_back(marker);
            const auto picked=zima::viewer::ordered_viewer_candidates(markers,{0,0,10},{0,0,-1},.01);
            // Render markers have used MeshView's projected, screen-sized
            // stroke picker since c0163956b. World rays must not offer a second
            // target at their unscaled model-space position. FEM is unchanged.
            if(std::string_view(key).starts_with("render:"))
                require(picked.empty(),"Render marker exposed its unscaled world-space wire");
            else require(std::ranges::any_of(picked,[](const auto& c){return c.kind==zima::viewer::CandidateKind::Container&&c.owner_id=="scene-object";})&&
                    std::ranges::none_of(picked,[](const auto& c){return c.kind==zima::viewer::CandidateKind::Edge;}),
                    "FEM marker lost its owning object or became a model reference edge");
            require(zima::viewer::candidate_recolors_wire_edge(
                {zima::viewer::CandidateKind::Container,0,0,"scene-object"},marker),
                "Render/FEM object selection did not highlight its authored marker wire");
        }
        zima::kernel::ViewerEdge cosmetic_thread_edge;
        cosmetic_thread_edge.reference.semantic_key = "thread:wire:test:start";
        cosmetic_thread_edge.display_owner_id = "thread-container";
        zima::kernel::ViewerEdge cosmetic_thread_end = cosmetic_thread_edge;
        cosmetic_thread_end.reference.semantic_key = "thread:wire:test:end";
        constexpr std::size_t thread_segments = 32;
        for (std::size_t index = 0; index <= thread_segments; ++index) {
            const double angle = 2.0 * std::numbers::pi *
                static_cast<double>(index) / thread_segments;
            cosmetic_thread_edge.points.push_back(
                {std::cos(angle), -1.0, 5.0 + std::sin(angle)});
            cosmetic_thread_end.points.push_back(
                {std::cos(angle), 1.0, 5.0 + std::sin(angle)});
        }
        cosmetic_thread_mesh.edges.push_back(cosmetic_thread_edge);
        cosmetic_thread_mesh.edges.push_back(cosmetic_thread_end);
        const auto cosmetic_thread_candidates =
            zima::viewer::ordered_viewer_candidates(cosmetic_thread_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        require(std::ranges::any_of(cosmetic_thread_candidates,
                    [](const auto& candidate) {
                        return candidate.kind ==
                                zima::viewer::CandidateKind::Container &&
                            candidate.owner_id == "thread-container";
                    }) &&
                    std::ranges::none_of(cosmetic_thread_candidates,
                    [](const auto& candidate) {
                        return candidate.kind ==
                            zima::viewer::CandidateKind::Edge;
                    }) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        {zima::viewer::CandidateKind::Container, 0.0, 0,
                         "thread-container"}, cosmetic_thread_edge) &&
                    zima::viewer::container_candidate(
                        cosmetic_thread_mesh, "thread-container").has_value(),
                "Cosmetic Thread cylindrical envelope was not selectable as "
                "its parent Container or leaked as a topological Edge");
        for(auto& edge:cosmetic_thread_mesh.edges)edge.reference.owner_id="thread-container";
        const auto labelled_cosmetic=zima::viewer::ordered_viewer_candidates(
            cosmetic_thread_mesh,{0,-1,0},{0,0,1},.01);
        require(std::ranges::any_of(labelled_cosmetic,[](const auto& c) {
            return c.kind==zima::viewer::CandidateKind::Container&&c.owner_id=="thread-container";
        })&&std::ranges::none_of(labelled_cosmetic,[](const auto& c) {
            return c.kind==zima::viewer::CandidateKind::Edge;
        }),"A persisted cosmetic wire label was offered as a real boundary edge");
        {
            using namespace zima;
            kernel::ViewerMesh threaded;
            // Deliberately coarse facets. The oblique limit must use the exact
            // radius (5), even though this display chord intersects at y=-4.
            threaded.vertices={{-3,-4,-10},{3,-4,-10},{0,-4,40},
                               {-3,-3,-10},{3,-3,-10},{0,-3,40}};
            threaded.triangles={0,1,2,3,4,5};
            threaded.triangle_references.push_back({"blank","wall","part"});
            threaded.triangle_references.push_back({"tap","thread:surface:root","part"});
            viewer::ThreadPickBand band{"tap","part","blank","wall",{},{0,0,1},{0,0,10},{0,1,1},5,2};
            const auto first=[&](double z) {
                const auto hits=viewer::ordered_viewer_candidates(threaded,{}, {0,-20,z},{0,1,0},.01,
                    false,false,false,nullptr,nullptr,{},nullptr,nullptr,nullptr,std::span{&band,1});
                const auto owners=viewer::filter_candidates(hits,{viewer::CandidateKind::Container});
                require(!owners.empty(),"Lost the visible stock while picking threads");
                return owners.front().owner_id;
            };
            require(first(1.9)=="blank"&&first(2.)=="tap"&&first(14.5)=="tap"&&first(15.1)=="blank",
                "Thread pick limits must follow the cylinder and end plane");
            band.path="other";
            require(first(7.)=="blank","Thread selection leaked across occurrences");
            band.path="part";
            threaded.vertices.insert(threaded.vertices.end(),{{-3,-8,-10},{3,-8,-10},{0,-8,40}});
            threaded.triangles.insert(threaded.triangles.end(),{6,7,8});
            threaded.triangle_references.push_back({"cover","front","part"});
            require(first(7.)=="cover","Invisible thread selector stole a nearer surface");
        }
        const zima::viewer::ViewerCandidate face_overlay{
            zima::viewer::CandidateKind::Face, 0.0, 0,
            "source", "step:face:#42", "5:first",
            zima::viewer::CandidateGeometry::OriginalReference};
        require(!zima::viewer::candidate_recolors_wire_edge(
                    face_overlay, first_occurrence_wire),
                "Face overlay incorrectly entered the cheap whole-body wire path");
        auto imported_step_wire = first_occurrence_wire;
        imported_step_wire.reference.instance_path.clear();
        imported_step_wire.display_owner_id = "step-container";
        const zima::viewer::ViewerCandidate imported_step_container{
            zima::viewer::CandidateKind::Container, 0.0, 0,
            "step-container", {}, {},
            zima::viewer::CandidateGeometry::OriginalReference};
        const zima::viewer::ViewerCandidate different_solid_container{
            zima::viewer::CandidateKind::Container, 0.0, 0,
            "different-container", {}, {},
            zima::viewer::CandidateGeometry::OriginalReference};
        require(zima::viewer::candidate_recolors_wire_edge(
                    imported_step_container, imported_step_wire) &&
                    !zima::viewer::candidate_recolors_wire_edge(
                        different_solid_container, imported_step_wire),
                "Imported STEP Container did not recolour only its existing wire");
        auto imported_iges_wire = imported_step_wire;
        imported_iges_wire.reference.owner_id = "step-container";
        imported_iges_wire.reference.semantic_key = "iges:edge:de:17";
        require(zima::viewer::candidate_recolors_wire_edge(imported_step_container, imported_iges_wire) &&
            !zima::viewer::candidate_uses_original_container_wire_edge(imported_step_container, imported_iges_wire),
            "IGES Container must use its existing display wire, not the original topology overlay");
        auto native_original_wire = imported_step_wire;
        native_original_wire.reference.owner_id = "native-container";
        native_original_wire.reference.semantic_key = "x_min:y_min";
        const zima::viewer::ViewerCandidate native_container{
            zima::viewer::CandidateKind::Container, 0.0, 0,
            "native-container", {}, {},
            zima::viewer::CandidateGeometry::Display};
        require(zima::viewer::candidate_uses_original_container_wire_edge(
                    native_container, native_original_wire) &&
                    !zima::viewer::candidate_uses_original_container_wire_edge(
                        imported_step_container, imported_step_wire) &&
                    !zima::viewer::candidate_uses_original_container_wire_edge(
                        face_overlay, native_original_wire),
                "Native history Container did not choose its complete original "
                "wire independently of Face references and large STEP hover");
        auto native_seam=native_original_wire;native_seam.parameter_seam=true;
        require(!zima::viewer::candidate_uses_original_container_wire_edge(native_container,native_seam),
            "A parameter seam was treated as an authored preview stroke");
        require(!zima::viewer::candidate_uses_face_boundary_overlay(
                    imported_step_container) &&
                    zima::viewer::candidate_uses_face_boundary_overlay(face_overlay),
                "Whole STEP Container still entered the derived face-boundary overlay");
        auto fillet_boundary = native_original_wire;
        fillet_boundary.reference = {"box", "x_min:y_min", {}};
        fillet_boundary.display_owner_id = "fillet-a";
        fillet_boundary.edge_treatment_owner_ids = {"fillet-a"};
        const zima::kernel::FaceReference first_support{
            "box", "face:x_min", {}};
        const zima::kernel::FaceReference second_support{
            "box", "face:y_min", {}};
        const zima::kernel::FaceReference fillet_face{
            "fillet-a", "fillet:face:from:source", {}};
        fillet_boundary.edge_treatment_side_references = {
            first_support, fillet_face};
        auto shared_treatment_boundary = fillet_boundary;
        shared_treatment_boundary.reference.semantic_key = "x_min:z_min";
        shared_treatment_boundary.edge_treatment_owner_ids = {
            "fillet-a", "chamfer-b"};
        shared_treatment_boundary.edge_treatment_side_references = {
            second_support, fillet_face};
        auto terminal_treatment_edge = fillet_boundary;
        terminal_treatment_edge.reference.semantic_key = "fillet:end";
        terminal_treatment_edge.edge_treatment_side_references = {
            {"box", "face:end", {}}, fillet_face};
        auto unrelated_boundary = fillet_boundary;
        unrelated_boundary.reference.semantic_key = "y_min:z_min";
        unrelated_boundary.display_owner_id = "fillet-other";
        unrelated_boundary.edge_treatment_owner_ids = {"fillet-other"};
        const zima::viewer::ViewerCandidate fillet_container{
            zima::viewer::CandidateKind::Container, 0.0, 0,
            "fillet-a", {}, {}, zima::viewer::CandidateGeometry::Display};
        const zima::viewer::ViewerCandidate unrelated_treatment_container{
            zima::viewer::CandidateKind::Container, 0.0, 0,
            "fillet-other", {}, {}, zima::viewer::CandidateGeometry::Display};
        require(zima::viewer::candidate_recolors_wire_edge(
                        fillet_container, fillet_boundary) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        fillet_container, shared_treatment_boundary) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        fillet_container, terminal_treatment_edge) &&
                    !zima::viewer::candidate_recolors_wire_edge(
                        fillet_container, unrelated_boundary) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        unrelated_treatment_container, unrelated_boundary),
                "Ordinary treatment hover omitted its displayed boundaries or claimed another feature's edges");
        zima::kernel::ViewerMesh infinite_line_mesh;
        infinite_line_mesh.edges.push_back({
            {{-1.0, 0.0, 5.0}, {1.0, 0.0, 5.0}},
            {"sketch", "segment:centerline"}, true, true, true, true});
        const auto infinite_line_candidates =
            zima::viewer::ordered_edge_candidates(infinite_line_mesh,
                {50.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        require(infinite_line_candidates.size() == 1,
                "Unbounded Sketch centerline remained pickable only between defining points");
        zima::kernel::ViewerMesh ordinary_sketch_mesh;
        ordinary_sketch_mesh.edges.push_back({
            {{-5.0, 0.0, 5.0}, {5.0, 0.0, 5.0}},
            {"owned-sketch", "segment:profile"}, false, true,
            false, false, false, "sketch-container"});
        const auto ordinary_sketch_candidates =
            zima::viewer::ordered_viewer_candidates(ordinary_sketch_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        const auto ordinary_sketch_containers = zima::viewer::filter_candidates(
            ordinary_sketch_candidates,
            {zima::viewer::CandidateKind::Container});
        const auto tree_sketch_candidate = zima::viewer::container_candidate(
            ordinary_sketch_mesh, "sketch-container");
        require(ordinary_sketch_containers.size() == 1 &&
                    ordinary_sketch_containers.front().owner_id ==
                        "sketch-container" &&
                    ordinary_sketch_containers.front().semantic_key.empty() &&
                    tree_sketch_candidate &&
                    tree_sketch_candidate->semantic_key.empty() &&
                    zima::viewer::candidate_recolors_wire_edge(
                        *tree_sketch_candidate,
                        ordinary_sketch_mesh.edges.front()) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        ordinary_sketch_candidates.front(),
                        ordinary_sketch_mesh.edges.front()),
                "Ordinary View did not expose the whole owned Sketch as its "
                "parent history Container through the common cyan wire");
        const auto direct_sketch_child_candidate =
            zima::viewer::container_candidate(ordinary_sketch_mesh, "owned-sketch");
        require(direct_sketch_child_candidate &&
                    direct_sketch_child_candidate->semantic_key == "sketch" &&
                    zima::viewer::candidate_recolors_wire_edge(
                        *direct_sketch_child_candidate,
                        ordinary_sketch_mesh.edges.front()),
                "Direct Sketch child selection lost its native Sketch wire");
        mesh.points = {
            {{0.0, 0.0, 4.0}, {"front", "vertex-a"}},
            {{0.0, 0.0, 9.0}, {"back", "vertex-b"}},
        };
        const auto points = zima::viewer::ordered_vertex_candidates(
            mesh, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        require(points.size() == 2 && points[0].reference.semantic_key == "vertex-a" &&
                    points[1].reference.semantic_key == "vertex-b",
                "Vertex candidates do not use stable references in depth order");
        zima::kernel::ViewerMesh construction_point_mesh;
        {
            zima::kernel::ViewerMesh curve_points;
            curve_points.points.push_back({{0,0,5},{"child:origin","point",{}},{},true});
            curve_points.points.back().display_owner_id = "curve";
            const auto candidates = zima::viewer::ordered_viewer_candidates(
                curve_points,{0,0,0},{0,0,1},0.01);
            bool child_reference = false, parent_container = false;
            for (const auto& candidate : candidates) {
                if (candidate.kind == zima::viewer::CandidateKind::Vertex)
                    child_reference |= candidate.owner_id == "child:origin" && candidate.semantic_key == "point";
                if (candidate.kind == zima::viewer::CandidateKind::Container) {
                    require(candidate.owner_id == "curve", "Curve point selected a detached child container");
                    parent_container = true;
                }
            }
            require(child_reference && parent_container,
                "Curve point must offer its actual reference and owning Curve");
        }
        construction_point_mesh.points.push_back({
            {0.0, 0.0, 5.0}, {"point-container:origin", "point"}, "Bod001"});
        const auto construction_point_candidates =
            zima::viewer::ordered_viewer_candidates(construction_point_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        const auto construction_point_containers = zima::viewer::filter_candidates(
            construction_point_candidates,
            {zima::viewer::CandidateKind::Container});
        const auto construction_point_vertices = zima::viewer::filter_candidates(
            construction_point_candidates,
            {zima::viewer::CandidateKind::Vertex});
        require(construction_point_containers.size() == 1 &&
                    construction_point_containers.front().owner_id ==
                        "point-container" &&
                    construction_point_vertices.size() == 1 &&
                    construction_point_vertices.front().owner_id ==
                        "point-container:origin",
                "Point marker did not expose its container and persisted point roles");
        zima::kernel::ViewerMesh solid_origin_mesh;
        solid_origin_mesh.points.push_back({
            {0.0, 0.0, 5.0},
            {"box-container", "container:origin-marker"}});
        const auto solid_origin_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(solid_origin_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::Container});
        require(solid_origin_candidates.size() == 1 &&
                    solid_origin_candidates.front().owner_id ==
                        "box-container" &&
                    solid_origin_candidates.front().semantic_key == "solid",
                "Basic-solid origin marker did not confirm its owning container");
        const auto tree_point_confirmation = zima::viewer::container_candidate(
            construction_point_mesh, "point-container");
        require(tree_point_confirmation &&
                    tree_point_confirmation->kind ==
                        zima::viewer::CandidateKind::Container &&
                    tree_point_confirmation->owner_id == "point-container",
                "Tree could not confirm the Point container marker");
        zima::kernel::ViewerMesh construction_plane_mesh;
        construction_plane_mesh.edges.push_back({
            {{-1.0, 0.0, 5.0}, {1.0, 0.0, 5.0}},
            {"plane-container:entity", "border"}, false, true});
        construction_plane_mesh.original_references.edges.push_back({
            {{-1.0, 0.0, 5.0}, {1.0, 0.0, 5.0}},
            {"plane-container:entity", "border"}, false, true});
        const auto construction_plane_faces = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(construction_plane_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::Plane});
        require(construction_plane_faces.size() == 1 &&
                    construction_plane_faces.front().owner_id ==
                        "plane-container:entity" &&
                    construction_plane_faces.front().semantic_key == "plane",
                "Plane rectangle did not expose the stable Plane entity on hover");
        const auto all_candidates = zima::viewer::ordered_viewer_candidates(
            mesh, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        const auto edge_contract = zima::viewer::filter_candidates(
            all_candidates, {zima::viewer::CandidateKind::Edge});
        require(edge_contract.size() == 2 &&
                    edge_contract.front().kind == zima::viewer::CandidateKind::Edge,
                "Display-only OCCT edge leaked into the selectable candidate list");
        mesh.axes.push_back({
            {0.0, 0.0, 5.0}, {0.0, 0.0, 1.0}, 10.0,
            {"axis-owner", "axis:z", "4:part"}});
        const auto axis_candidates = zima::viewer::ordered_axis_candidates(
            mesh, {0.05, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.1);
        require(axis_candidates.size() == 1 &&
                    axis_candidates.front().reference.semantic_key == "axis:z",
                "Viewer did not pick the exact persisted axis");
        const auto axis_contract = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {0.05, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.1),
            {zima::viewer::CandidateKind::Axis});
        require(axis_contract.size() == 1 &&
                    axis_contract.front().kind == zima::viewer::CandidateKind::Axis &&
                    axis_contract.front().instance_path == "4:part",
                "Axis selection contract left the common candidate list");
        zima::kernel::ViewerMesh sketch_origin_priority_mesh;
        sketch_origin_priority_mesh.points.push_back({
            {0.0, 0.0, 5.001},
            {"sketch", "external_point:sketch_origin"}});
        sketch_origin_priority_mesh.axes.push_back({
            {0.0, 0.0, 5.0}, {1.0, 0.0, 0.0}, 10.0,
            {"sketch", "sketch_axis:x"}});
        const auto sketch_origin_priority = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(sketch_origin_priority_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::SketchExternalReference,
             zima::viewer::CandidateKind::SketchAxis});
        require(sketch_origin_priority.size() == 2 &&
                    sketch_origin_priority.front().kind ==
                        zima::viewer::CandidateKind::SketchExternalReference &&
                    sketch_origin_priority.front().semantic_key ==
                        "external_point:sketch_origin",
                "Sketch origin point did not take stable priority over its axes");
        {
            const zima::viewer::ViewerCandidate origin{zima::viewer::CandidateKind::SketchExternalReference,0,0,"sketch","external_point:sketch_origin"};
            for(const auto& other:std::vector<zima::viewer::ViewerCandidate>{
                {zima::viewer::CandidateKind::SketchPoint,0,0,"sketch","point:existing"},
                {zima::viewer::CandidateKind::SketchExternalReference,0,0,"sketch","sketch_intersection:a:b"},
                {zima::viewer::CandidateKind::SketchExternalReference,0,0,"sketch","sketch_midpoint:a"},
                {zima::viewer::CandidateKind::SketchAxis,0,0,"sketch","sketch_axis:x"}})
                require(zima::app::sketch_placement_pick_priority(origin)<zima::app::sketch_placement_pick_priority(other)&&
                    zima::app::sketch_point_pick_priority(origin)<zima::app::sketch_point_pick_priority(other),"Origin lost command priority to another snap relation");
        }
        {
            using namespace zima;
            for(unsigned plane=0;plane<3;++plane)for(const double x:{-.009,.009})for(const double y:{-.009,.009}) {
                const auto point=[&](double a,double b,double c){return plane==0?kernel::Vec3{a,b,c}:plane==1?kernel::Vec3{a,c,b}:kernel::Vec3{c,a,b};};
                kernel::ViewerMesh mesh;
                mesh.points.push_back({point(0,0,5),{"sketch","external_point:sketch_origin","occurrence"}});
                mesh.axes.push_back({point(0,0,5),point(1,0,0),10,{"sketch","sketch_axis:x","occurrence"}});
                mesh.axes.push_back({point(0,0,5),point(0,1,0),10,{"sketch","sketch_axis:y","occurrence"}});
                const auto pick=[&](double a,double b){return viewer::filter_candidates(viewer::ordered_viewer_candidates(mesh,point(a,b,0),point(0,0,1),.01),
                    {viewer::CandidateKind::SketchExternalReference,viewer::CandidateKind::SketchAxis});};
                const auto crossing=pick(x,y);
                require(crossing.size()==3&&crossing.front().semantic_key=="external_point:sketch_origin","Two-axis hit selected only one coordinate instead of the real Origin");
                const auto single=pick(x,.02);
                require(single.size()==1&&single.front().kind==viewer::CandidateKind::SketchAxis,"Single-axis hit acquired an unintended Origin anchor");
                mesh.axes.back().reference.owner_id="other-sketch";
                require(std::ranges::none_of(pick(x,y),[](const auto& c){return c.semantic_key=="external_point:sketch_origin";}),"Axes from different Sketches fabricated an Origin intersection");
            }
        }
        for (bool vertical : {false, true}) for (bool construction : {false, true}) {
            zima::kernel::ViewerMesh overlap;
            overlap.axes.push_back({{0,0,0},vertical?zima::kernel::Vec3{0,1,0}:zima::kernel::Vec3{1,0,0},
                100,{"sketch",vertical?"sketch_axis:y":"sketch_axis:x"}});
            const zima::kernel::Vec3 first=vertical?zima::kernel::Vec3{0,10,0}:zima::kernel::Vec3{10,0,0};
            const zima::kernel::Vec3 last=vertical?zima::kernel::Vec3{0,30,0}:zima::kernel::Vec3{30,0,0};
            overlap.edges.push_back({{first,last},{"sketch","segment:authored"},construction});
            overlap.points.push_back({last,{"sketch","point:end"}});
            const auto middle=vertical?zima::kernel::Vec3{0,17,-10}:zima::kernel::Vec3{17,0,-10};
            auto hits=zima::viewer::ordered_viewer_candidates(overlap,middle,{0,0,1},.01);
            require(!hits.empty()&&hits.front().kind==zima::viewer::CandidateKind::SketchSegment,
                "Built-in Sketch axis hides an authored segment");
            require(std::ranges::any_of(hits,[](const auto& hit){return hit.kind==zima::viewer::CandidateKind::SketchAxis;}),
                "Overlapping Sketch axis disappeared from RMB cycling");
            hits=zima::viewer::ordered_viewer_candidates(overlap,{last.x,last.y,-10},{0,0,1},.01);
            require(!hits.empty()&&hits.front().kind==zima::viewer::CandidateKind::SketchPoint,
                "Built-in Sketch axis hides a native endpoint");
        }
        mesh.dimensions.push_back({
            {-1.0, 0.0, 5.0}, {1.0, 0.0, 5.0},
            {-1.0, 1.0, 5.0}, {1.0, 1.0, 5.0}, 2.0,
            {"sketch", "dimension:length"}});
        const auto dimension_contract = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::Dimension});
        require(dimension_contract.size() == 1 &&
                    dimension_contract.front().owner_id == "sketch",
                "Dimension selection contract left the common candidate list");
        zima::kernel::ViewerMesh angular_dimension_mesh;
        zima::kernel::ViewerDimension angular_dimension{
            {0.0, 0.0, 5.0}, {0.0, 0.0, 5.0},
            {1.0, 0.0, 5.0}, {0.0, 1.0, 5.0}, 90.0,
            {"sketch", "dimension:angle"}, "∠ ", "°"};
        angular_dimension.kind =
            zima::kernel::ViewerDimensionKind::Angular;
        angular_dimension.sweep_degrees = 90.0;
        angular_dimension_mesh.dimensions.push_back(angular_dimension);
        const auto angular_dimension_candidates =
            zima::viewer::filter_candidates(
                zima::viewer::ordered_viewer_candidates(
                    angular_dimension_mesh, {0.70710678, 0.70710678, 0.0},
                    {0.0, 0.0, 1.0}, 0.03),
                {zima::viewer::CandidateKind::Dimension});
        require(angular_dimension_candidates.size() == 1 &&
                    angular_dimension_candidates.front().semantic_key ==
                        "dimension:angle",
                "Angular dimension arc did not use the common picker");
        mesh.constraint_markers.push_back({
            {0.0, 2.0, 5.0}, "H", {"sketch", "constraint:horizontal"}});
        const auto constraint_contract = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {0.0, 2.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::SketchConstraint});
        require(constraint_contract.size() == 1 &&
                    constraint_contract.front().owner_id == "sketch" &&
                    constraint_contract.front().semantic_key ==
                        "constraint:horizontal",
                "Constraint marker did not use the common hover/click candidate list");
        const auto visible_glyph_constraint = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                mesh, {0.015, 2.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::SketchConstraint});
        require(visible_glyph_constraint.size() == 1,
            "Visible offset constraint glyph was not offered on hover");
        zima::kernel::ViewerMesh trim_mesh;
        trim_mesh.edges.push_back({
            {{-2.0, 0.0, 5.0}, {2.0, 0.0, 5.0}},
            {"sketch", "trim_piece:7"}, false, true});
        const auto trim_contract = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                trim_mesh, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::SketchTrimPiece});
        require(trim_contract.size() == 1 &&
                    trim_contract.front().owner_id == "sketch" &&
                    trim_contract.front().semantic_key == "trim_piece:7",
                "Trim hover and click did not use one common viewer candidate");
        const std::vector<zima::viewer::ViewerCandidate> sketch_segments{
            {zima::viewer::CandidateKind::SketchSegment, 1.0, 0,
             "sketch", "segment:profile"},
            {zima::viewer::CandidateKind::SketchSegment, 2.0, 1,
             "sketch", "segment:construction"},
            {zima::viewer::CandidateKind::SketchPoint, 3.0, 2,
             "sketch", "point:a"}};
        const auto construction_contract = zima::viewer::filter_candidates(
            sketch_segments, {zima::viewer::CandidateKind::SketchSegment},
            [](const auto& candidate) {
                return candidate.semantic_key == "segment:construction";
            });
        require(construction_contract.size() == 1 &&
                    construction_contract.front().semantic_key ==
                        "segment:construction" &&
                    construction_contract.front().distance == 2.0,
                "Command candidate filter changed order or offered an invalid segment");
        zima::kernel::ViewerMesh elliptical_arc_mesh;
        elliptical_arc_mesh.edges.push_back({
            {{-2.0, 0.0, 5.0}, {2.0, 0.0, 5.0}},
            {"sketch", "elliptical_arc:arc-a"}, false, true});
        const auto elliptical_arc_contract = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(
                elliptical_arc_mesh, {0.0, 0.0, 0.0},
                {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::SketchCurve});
        require(elliptical_arc_contract.size() == 1 &&
                    elliptical_arc_contract.front().semantic_key ==
                        "elliptical_arc:arc-a",
                "Persisted elliptical Arc was not exposed by the SketchCurve contract");
        const auto container_contract = zima::viewer::filter_candidates(
            all_candidates, {zima::viewer::CandidateKind::Container});
        require(container_contract.size() == 2 &&
                    container_contract.front().owner_id == "front-container",
                "Default container contract did not preserve leaf-first depth order");
        const auto tree_confirmation =
            zima::viewer::container_candidate(mesh, "back-container");
        require(tree_confirmation &&
                    tree_confirmation->kind == zima::viewer::CandidateKind::Container &&
                    tree_confirmation->owner_id == "back-container",
                "Tree selection did not resolve the same stable container candidate");
        require(!zima::viewer::container_candidate(mesh, "missing-container"),
                "Tree selection accepted a container absent from viewer data");
        zima::kernel::ViewerMesh curve_mesh;
        zima::kernel::ViewerEdge curve_first;
        curve_first.points = {{-2.0, 0.0, 5.0}, {0.0, 0.0, 5.0}};
        curve_first.reference = {
            "curve-entity", "curve:segment:point-a:point-b", {}};
        curve_first.display_owner_id = "curve-container";
        zima::kernel::ViewerEdge curve_second;
        curve_second.points = {{0.0, 0.0, 5.0}, {2.0, 0.0, 5.0}};
        curve_second.reference = {
            "curve-entity", "curve:segment:point-b:point-c", {}};
        curve_second.display_owner_id = "curve-container";
        curve_mesh.edges = {curve_first, curve_second};
        const auto curve_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(curve_mesh,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::Container});
        const auto curve_tree_candidate =
            zima::viewer::container_candidate(curve_mesh, "curve-container");
        require(curve_candidates.size() == 1 &&
                    curve_candidates.front().owner_id == "curve-container" &&
                    curve_tree_candidate &&
                    curve_tree_candidate->owner_id == "curve-container" &&
                    zima::viewer::candidate_recolors_wire_edge(
                        curve_candidates.front(), curve_first) &&
                    zima::viewer::candidate_recolors_wire_edge(
                        curve_candidates.front(), curve_second),
                "3D Curve hover, LMB and Tree did not resolve one complete container");
        auto trajectory=curve_first;
        trajectory.reference={"extrusion","curve:from:point-a","layout"};
        trajectory.display_owner_id="extrusion";
        curve_mesh.edges={trajectory};
        const auto trajectory_hits=zima::viewer::ordered_viewer_candidates(curve_mesh,{-1,0,0},{0,0,1},.01);
        const auto whole=zima::viewer::filter_candidates(trajectory_hits,{zima::viewer::CandidateKind::Container});
        const auto individual=zima::viewer::filter_candidates(trajectory_hits,{zima::viewer::CandidateKind::Edge});
        require(whole.size()==1&&whole.front().owner_id=="extrusion"&&whole.front().instance_path=="layout"&&
            zima::viewer::candidate_recolors_wire_edge(whole.front(),trajectory)&&
            individual.size()==1&&individual.front().semantic_key==trajectory.reference.semantic_key,
            "Point trajectory lost its feature or individual edge identity");
        const zima::viewer::ViewerCandidate layout{zima::viewer::CandidateKind::Occurrence,0,0,{},{},"layout"};
        auto profile_edge=trajectory;
        profile_edge.reference={"profile","segment:top","layout"};
        profile_edge.overlay=true;
        profile_edge.display_owner_id="sketch-feature";
        require(zima::viewer::candidate_recolors_wire_edge(layout,profile_edge)&&
            !zima::viewer::candidate_recolors_wire_edge(whole.front(),profile_edge),
            "Selecting a layout must include its Sketch while selecting its extrusion must not");
        profile_edge.reference.instance_path="other";
        require(!zima::viewer::candidate_recolors_wire_edge(layout,profile_edge),"Other occurrence Sketch highlighted");
        profile_edge.reference={"profile","external_edge:source","layout"};
        require(!zima::viewer::candidate_recolors_wire_edge(layout,profile_edge),"Read-only reference highlighted");
        // A rounding-only hit must resolve to the same complete route owner.
        auto rounding = curve_first;
        rounding.reference.semantic_key = "curve:rounding:point-b";
        rounding.points = {{-1,1,5},{0,0,5},{1,1,5}};
        rounding.overlay = true;
        curve_mesh.edges = {rounding};
        const auto rounded_candidates = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(curve_mesh,
                {0,0,0}, {0,0,1}, 0.01), {zima::viewer::CandidateKind::Container});
        require(rounded_candidates.size()==1 && rounded_candidates.front().owner_id=="curve-container" &&
            zima::viewer::candidate_recolors_wire_edge(rounded_candidates.front(), rounding),
            "Rounded 3D Curve cannot be selected/highlighted as its owning container");
        zima::kernel::ViewerMesh separated;
        separated.vertices = {
            {-1.0, -1.0, 5.0}, {1.0, -1.0, 5.0}, {0.0, 1.0, 5.0}};
        separated.triangles = {0, 1, 2};
        separated.triangle_references = {{}};
        separated.original_references.vertices = separated.vertices;
        separated.original_references.triangles = separated.triangles;
        separated.original_references.triangle_references = {
            {"original-box", "z_max", "8:assembly4:part"}};
        separated.triangle_references = {
            {"original-box", "z_max", "8:assembly4:part"}};
        const auto separated_candidates = zima::viewer::ordered_viewer_candidates(
            separated, {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01);
        const auto separated_faces = zima::viewer::filter_candidates(
            separated_candidates, {zima::viewer::CandidateKind::Face});
        require(separated_faces.size() == 1 &&
                    separated_faces.front().owner_id == "original-box" &&
                    separated_faces.front().geometry ==
                        zima::viewer::CandidateGeometry::Display &&
                    separated_faces.front().semantic_key == "z_max" &&
                    separated_faces.front().instance_path == "8:assembly4:part",
                "Assembly visible fragment lost its original face/occurrence identity");
        auto trimmed = separated;
        for (auto& vertex : trimmed.vertices) vertex.x *= 0.25;
        const auto removed_faces = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(trimmed,{0.6,-0.5,0},{0,0,1},0.01),
            {zima::viewer::CandidateKind::Face});
        require(removed_faces.empty(), "Assembly offered a removed part of an original face");
        {
            const auto encode=[](const std::string& owner,const std::string& key) {
                return std::to_string(owner.size())+":"+owner+std::to_string(key.size())+":"+key+"0:";
            };
            const auto split=[](const std::string& parent) {
                return "boolean:subtract:split-face:from:"+std::to_string(parent.size())+":"+parent+":boundary:test";
            };
            auto fragment=trimmed;
            const auto ancestry=split(encode("older-cut",split(encode("original-box","z_max"))));
            fragment.triangle_references[0]={"latest-cut",ancestry,"8:assembly4:part"};
            const auto offered=zima::viewer::filter_candidates(
                zima::viewer::ordered_viewer_candidates(fragment,{0,0,0},{0,0,1},.01),
                {zima::viewer::CandidateKind::Face});
            require(offered.size()==1&&offered[0].geometry==zima::viewer::CandidateGeometry::Display&&
                offered[0].owner_id=="latest-cut"&&offered[0].semantic_key==ancestry,
                "Placement did not offer the actual trimmed display fragment");
            const auto source=zima::app::placement_reference_source_candidate(offered[0]);
            const auto external_source=zima::app::sketch_external_reference_source_candidate(offered[0]);
            require(!zima::app::sketch_external_reference_has_stable_geometry(offered[0],false)&&
                external_source.owner_id=="latest-cut"&&external_source.semantic_key==ancestry&&
                external_source.instance_path=="8:assembly4:part"&&
                offered[0].owner_id=="latest-cut"&&offered[0].semantic_key==ancestry&&
                external_source.geometry_index==offered[0].geometry_index,
                "Ordinary Sketch Reference replaced the clicked descendant with its parent");
            auto analytic_fragment=fragment;
            auto plane=std::make_shared<zima::kernel::SurfaceGeometry>();
            plane->kind=zima::kernel::SurfaceGeometry::Kind::Plane;
            analytic_fragment.original_references.triangle_references[0].surface=plane;
            require(!analytic_fragment.triangle_references[0].surface&&
                zima::app::sketch_external_reference_has_stable_geometry(
                    offered[0],false,false,&analytic_fragment),
                "Ordinary Sketch Reference lost an analytic source face after Boolean ancestry");
            analytic_fragment.original_references.triangle_references[0].instance_path=
                "8:assembly5:other";
            require(!zima::app::sketch_external_reference_has_stable_geometry(
                    offered[0],false,false,&analytic_fragment),
                "Ordinary Sketch Reference borrowed analytic support from another occurrence");
            const auto reference_kinds=zima::app::sketch_external_reference_candidate_kinds(false);
            // Certified planar faces supply an individual infinite support;
            // the stable-geometry predicate above rejects uncertified faces.
            require(std::ranges::find(reference_kinds,zima::viewer::CandidateKind::Face)!=reference_kinds.end()&&
                std::ranges::find(reference_kinds,zima::viewer::CandidateKind::Edge)!=reference_kinds.end()&&
                std::ranges::find(reference_kinds,zima::viewer::CandidateKind::Axis)!=reference_kinds.end()&&
                std::ranges::find(reference_kinds,zima::viewer::CandidateKind::Plane)!=reference_kinds.end(),
                "Ordinary Reference command did not retain its individual source kinds");
            require(zima::app::sketch_external_reference_candidate_kinds(true)==
                std::vector{zima::viewer::CandidateKind::Edge,
                    zima::viewer::CandidateKind::Face,
                    zima::viewer::CandidateKind::SketchSegment,
                    zima::viewer::CandidateKind::SketchCurve},
                "Reference to outline lost its body or native Sketch curve selection kinds");
            for(const auto kind:{zima::viewer::CandidateKind::Edge,zima::viewer::CandidateKind::Axis,
                    zima::viewer::CandidateKind::Plane,zima::viewer::CandidateKind::Vertex,
                    zima::viewer::CandidateKind::SketchSegment,zima::viewer::CandidateKind::SketchCurve,
                    zima::viewer::CandidateKind::SketchPoint}) {
                auto candidate=offered[0];candidate.kind=kind;
                candidate.geometry=zima::viewer::CandidateGeometry::OriginalReference;
                require(zima::app::sketch_external_reference_has_stable_geometry(candidate,false),
                    "Ordinary Reference rejected persisted individual geometry");
            }
            require(!zima::app::sketch_external_reference_has_stable_geometry(
                {zima::viewer::CandidateKind::Edge,0,0,"anonymous-result","edge",{},zima::viewer::CandidateGeometry::Display},false),
                "Ordinary Sketch references admitted an operational result edge");
            {
                zima::kernel::ViewerMesh visible;
                zima::kernel::ViewerEdge edge;edge.reference={"extrusion","start:segment:1","nested"};
                edge.points={{0,0,0},{10,0,0}};visible.edges.push_back(edge);
                zima::viewer::ViewerCandidate candidate{zima::viewer::CandidateKind::Edge,0,0,
                    edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path,
                    zima::viewer::CandidateGeometry::Display};
                require(zima::app::sketch_external_reference_has_stable_geometry(candidate,false,false,&visible),
                    "Visible authored rim fragment was rejected by ordinary Sketch reference entry");
                zima::app::SketchExternalReferenceGeometryCheck check_source;
                require(!check_source(candidate,false,false,visible,0),
                    "Sketch reference admitted a displayed edge without authored support");
                visible.original_references.edges.push_back(edge);
                require(check_source(candidate,false,false,visible,1)&&check_source(candidate,false,false,visible,1),
                    "Sketch reference source index did not follow its source generation");
                visible.original_references.edges.clear();
                require(!check_source(candidate,false,false,visible,2),
                    "Sketch reference retained a removed authored support");
                require(!zima::app::sketch_external_reference_has_stable_geometry(candidate,false,true,&visible),
                    "Ordinary visible-edge admission changed Intersection source semantics");
                candidate.instance_path="another-occurrence";
                require(!zima::app::sketch_external_reference_has_stable_geometry(candidate,false,false,&visible),
                    "Visible Sketch reference accepted an identity from another occurrence");
                candidate.instance_path=edge.reference.instance_path;candidate.geometry_index=1;
                require(!zima::app::sketch_external_reference_has_stable_geometry(candidate,false,false,&visible),
                    "Visible Sketch reference accepted an absent fragment");
                zima::kernel::ViewerPoint point;point.reference={"extrusion","start:point:1","nested"};
                visible.points.push_back(point);candidate.kind=zima::viewer::CandidateKind::Vertex;
                candidate.geometry_index=0;candidate.semantic_key=point.reference.semantic_key;
                require(zima::app::sketch_external_reference_has_stable_geometry(candidate,false,false,&visible),
                    "Visible authored vertex was rejected by ordinary Sketch reference entry");
            }
            require(zima::app::sketch_external_reference_has_stable_geometry(
                {zima::viewer::CandidateKind::Edge,0,0,"round","fillet:edge:from:source",{},
                    zima::viewer::CandidateGeometry::Display},false)&&
                zima::app::sketch_external_reference_has_stable_geometry(
                {zima::viewer::CandidateKind::Edge,0,0,"bevel","chamfer:edge:from:source",{},
                    zima::viewer::CandidateGeometry::Display},false),
                "Ordinary Sketch references rejected stable Fillet/Chamfer result edges");
            const auto containers=zima::viewer::filter_candidates(
                zima::viewer::ordered_viewer_candidates(fragment,{0,0,0},{0,0,1},.01),
                {zima::viewer::CandidateKind::Container});
            require(containers.size()==1&&containers[0].owner_id=="original-box"&&
                zima::viewer::container_candidate(fragment,"original-box",source.instance_path)&&
                !zima::viewer::container_candidate(fragment,"latest-cut",source.instance_path),
                "Ordinary container picking attributed a cut face to the cutter instead of its source");
            require(source.owner_id=="original-box"&&source.semantic_key=="z_max"&&
                source.instance_path==offered[0].instance_path&&source.geometry_index==offered[0].geometry_index,
                "Visible fragment reference did not follow its persisted original ancestry");
            const std::set<zima::viewer::EdgeKey> inspected{{source.owner_id,source.semantic_key,source.instance_path}};
            require(zima::viewer::inspected_face_candidates(fragment,{}).empty()&&
                zima::viewer::inspected_face_candidates(fragment,{},{offered[0]}).empty(),
                "Empty reference inspection retained an unrelated confirmed face");
            auto highlights=zima::viewer::inspected_face_candidates(fragment,inspected);
            require(highlights.size()==1&&highlights[0].geometry==zima::viewer::CandidateGeometry::Display&&
                highlights[0].semantic_key==ancestry,"Inspection fell back to an untrimmed intermediate face");
            auto disconnected=fragment;
            disconnected.triangles.insert(disconnected.triangles.end(),fragment.triangles.begin(),fragment.triangles.end());
            disconnected.triangle_references.push_back({"latest-cut",ancestry+"-second",source.instance_path});
            require(zima::viewer::inspected_face_candidates(disconnected,inspected).size()==2,
                "Reopened original reference inspection lost a visible descendant");
            highlights=zima::viewer::inspected_face_candidates(disconnected,inspected,{offered[0]});
            require(highlights.size()==1&&highlights[0].semantic_key==ancestry,
                "Confirmation inspection changed the clicked fragment");
            disconnected.triangle_references[0].instance_path="8:assembly5:other";
            highlights=zima::viewer::inspected_face_candidates(disconnected,inspected,{offered[0]});
            require(highlights.size()==1&&highlights[0].semantic_key==ancestry+"-second",
                "Stale inspection confirmation crossed occurrence identities");
            require(zima::viewer::filter_candidates(
                zima::viewer::ordered_viewer_candidates(fragment,{.6,-.5,0},{0,0,1},.01),
                {zima::viewer::CandidateKind::Face}).empty(),
                "Placement offered an intermediate/untrimmed source region");
            const auto one=encode("one","face"),two=encode("two","face");
            auto treatment_fragment=fragment;
            treatment_fragment.triangle_references[0]={"latest-cut",split(encode("round","fillet:face:from:parent:test")),source.instance_path};
            treatment_fragment.original_references.triangle_references[0]={"round","fillet:face:from:parent:test",source.instance_path};
            const auto treatment_containers=zima::viewer::filter_candidates(
                zima::viewer::ordered_viewer_candidates(treatment_fragment,{0,0,0},{0,0,1},.01),
                {zima::viewer::CandidateKind::Container});
            require(!treatment_containers.empty()&&treatment_containers[0].owner_id=="round",
                "Cut Fillet hover highlighted the cutter instead of the Fillet");
            zima::kernel::ViewerEdge boundary;
            const zima::viewer::ViewerCandidate cutter{zima::viewer::CandidateKind::Container,0,0,"latest-cut",{},source.instance_path};
            boundary.reference.instance_path=source.instance_path;boundary.display_owner_id="original-box";
            boundary.edge_treatment_side_references={fragment.triangle_references[0],{"original-box","y_min",source.instance_path}};
            require(!zima::viewer::candidate_recolors_wire_edge(cutter,boundary),
                "Cut selection claimed an old face merely because a later Boolean trimmed it");
            boundary.edge_treatment_side_references[0]={"latest-cut","generated:profile",source.instance_path};
            require(!zima::viewer::candidate_recolors_wire_edge(cutter,boundary),
                "An adjacent new cutting face transferred an older edge's ownership");
            boundary.reference={"latest-cut","generated:intersection:from:profile",source.instance_path};
            boundary.display_owner_id="latest-cut";
            require(zima::viewer::candidate_recolors_wire_edge(cutter,boundary),
                "Cut hover omitted its own generated result boundary");
            auto other_cut=cutter;other_cut.instance_path="8:assembly5:other";
            require(!zima::viewer::candidate_recolors_wire_edge(other_cut,boundary),
                "Cut highlighting crossed repeated occurrence identities");
            auto cutter_wire=boundary;cutter_wire.reference={"latest-cut","start:feature-side:circle",source.instance_path};
            require(zima::viewer::candidate_uses_original_container_wire_edge(cutter,cutter_wire),
                "Cutter highlight lost its own authored tool wire");
            cutter_wire.reference.semantic_key="boolean:subtract:split-edge:from:original-prism:edge";
            require(!zima::viewer::candidate_uses_original_container_wire_edge(cutter,cutter_wire),
                "Cutter highlight includes operational fragments of the original prism");
            boundary.edge_treatment_side_references={treatment_fragment.triangle_references[0],{"body","plane"}};
            require(zima::viewer::edge_treatment_boundary_owners(boundary)==std::vector<std::string>{"round"},
                "Cut Fillet inspection lost its actual visible boundary");
            boundary.edge_treatment_side_references[1]={"round","fillet:face:another-patch"};
            require(zima::viewer::edge_treatment_boundary_owners(boundary).empty(),
                "Fillet inspection treated an internal patch join as its outer boundary");
            const auto prior_boundary_owners=[](const zima::kernel::ViewerEdge& edge) {
                std::set<std::string> owners(edge.edge_treatment_owner_ids.begin(),edge.edge_treatment_owner_ids.end());
                std::map<std::string,std::size_t> counts;
                for(const auto& side:edge.edge_treatment_side_references) {
                    auto owner=side.owner_id,key=side.semantic_key;
                    while(const auto parent=zima::kernel::boolean_face_parent(key)){owner=parent->first;key=parent->second;}
                    if(key.starts_with("fillet:face")||key.starts_with("chamfer:face"))++counts[owner];
                }
                for(const auto& [owner,count]:counts)if(count==1)owners.insert(owner);
                return std::vector<std::string>(owners.begin(),owners.end());
            };
            const std::vector<zima::kernel::FaceReference> side_cases{
                {"body","plane"},{"round","fillet:face:outer"},{"round","fillet:face:inner"},
                {"bevel","chamfer:face:outer"},{"cut",split(encode("round","fillet:face:outer"))},
                {"cut2",split(encode("cut",split(encode("bevel","chamfer:face:outer"))))},
                {"cut","boolean:subtract:split-face:from:999:invalid"},
                {"cut",split(one+two)}};
            for(const auto& a:side_cases)for(const auto& b:side_cases)for(bool explicit_owner:{false,true}) {
                zima::kernel::ViewerEdge edge;edge.edge_treatment_side_references={a,b};
                if(explicit_owner)edge.edge_treatment_owner_ids={"round","explicit","round"};
                require(zima::viewer::edge_treatment_boundary_owners(edge)==prior_boundary_owners(edge),
                    "Boundary owner preparation changed ordinary, nested Boolean or explicit ownership");
                edge.edge_treatment_side_references.compact();
                require(zima::viewer::edge_treatment_boundary_owners(edge)==prior_boundary_owners(edge),
                    "Boundary owner preparation changed packed side metadata");
            }
            require(!zima::kernel::boolean_face_parent("boolean:subtract:split-face:from:999:x:boundary:test")&&
                !zima::kernel::boolean_face_parent("boolean:subtract:split-face:from:"+
                    std::to_string(one.size())+":"+one+std::to_string(two.size())+":"+two+":boundary:test"),
                "Malformed face ancestry was accepted");
        }
        auto repeated = trimmed;
        repeated.vertices.insert(repeated.vertices.end(),trimmed.vertices.begin(),trimmed.vertices.end());
        repeated.triangles.insert(repeated.triangles.end(),{3,4,5});
        repeated.triangle_references.push_back({"original-box","z_max","8:assembly5:other"});
        repeated.original_references.vertices.insert(repeated.original_references.vertices.end(),
            separated.vertices.begin(),separated.vertices.end());
        repeated.original_references.triangles.insert(repeated.original_references.triangles.end(),{3,4,5});
        repeated.original_references.triangle_references.push_back({"original-box","z_max","8:assembly5:other"});
        const auto repeated_faces = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(repeated,{0,0,0},{0,0,1},0.01),
            {zima::viewer::CandidateKind::Face});
        require(repeated_faces.size()==2 && repeated_faces[0].instance_path!=repeated_faces[1].instance_path &&
            repeated_faces[0].geometry==zima::viewer::CandidateGeometry::Display &&
            repeated_faces[1].geometry==zima::viewer::CandidateGeometry::Display,
            "Repeated occurrences merged their visible source-face candidates");
        const auto separated_occurrences = zima::viewer::filter_candidates(
            separated_candidates, {zima::viewer::CandidateKind::Occurrence});
        const auto separated_containers = zima::viewer::filter_candidates(
            separated_candidates, {zima::viewer::CandidateKind::Container});
        require(separated_occurrences.size() == 1 &&
                    separated_occurrences.front().geometry ==
                        zima::viewer::CandidateGeometry::Display &&
                    separated_containers.size() == 1 &&
                    separated_containers.front().owner_id == "original-box" &&
                    separated_containers.front().geometry ==
                        zima::viewer::CandidateGeometry::Display,
                "Occurrence picking lost visible depth or container topology ownership");
        auto local_part = separated;
        auto threaded_hole = cosmetic_thread_mesh;
        const std::string active_path="8:assembly4:part";
        for(auto& edge:threaded_hole.edges)edge.reference.instance_path=active_path;
        threaded_hole.vertices={{-1,-1,4.5},{1,-1,4.5},{0,1,4.5},
            {9,-1,3},{11,-1,3},{10,1,3}};
        threaded_hole.triangles={0,1,2,3,4,5};
        threaded_hole.triangle_references={{"hole","wall",active_path},{"extrusion","cap",active_path}};
        threaded_hole.original_references.vertices={{-1,-1,4.5},{1,-1,4.5},{0,1,4.5},
            {-1,-1,3},{1,-1,3},{0,1,3}};
        threaded_hole.original_references.triangles=threaded_hole.triangles;
        threaded_hole.original_references.triangle_references=threaded_hole.triangle_references;
        const auto active_containers=zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(threaded_hole,{0,0,0},{0,0,1},.01),
            {zima::viewer::CandidateKind::Container});
        require(active_containers.size()==2&&active_containers[0].owner_id=="thread-container"&&
            active_containers[1].owner_id=="hole"&&active_containers[0].instance_path==active_path&&
            active_containers[1].geometry==zima::viewer::CandidateGeometry::Display,
            "Active Assembly Part offers removed extrusion geometry before its visible thread/hole");
        zima::kernel::ViewerMesh original_faces;
        original_faces.vertices=threaded_hole.original_references.vertices;
        original_faces.triangles=threaded_hole.original_references.triangles;
        original_faces.triangle_references=threaded_hole.original_references.triangle_references;
        const auto source_containers=zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(threaded_hole,original_faces,
                {0,0,0},{0,0,1},.01,false,true),{zima::viewer::CandidateKind::Container});
        require(std::ranges::any_of(source_containers,[](const auto& c){return c.owner_id=="extrusion";}),
            "Explicit original-container command lost its source geometry");
        local_part.triangle_references.front().instance_path.clear();
        const auto source_faces=zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(threaded_hole,original_faces,
                {0,0,0},{0,0,1},.01,false,false,true),{zima::viewer::CandidateKind::Face});
        require(std::ranges::any_of(source_faces,[](const auto& c){return c.owner_id=="extrusion"&&c.geometry==zima::viewer::CandidateGeometry::OriginalReference;}),
            "External face selection lost the original face removed by a later operation");
        local_part.original_references.triangle_references.front()
            .instance_path.clear();
        const auto local_part_containers = zima::viewer::filter_candidates(
            zima::viewer::ordered_viewer_candidates(local_part,
                {0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, 0.01),
            {zima::viewer::CandidateKind::Container});
        require(local_part_containers.size() == 1 &&
                    local_part_containers.front().owner_id == "original-box" &&
                    local_part_containers.front().geometry ==
                        zima::viewer::CandidateGeometry::Display,
                "Part hover did not use its visible persisted source face");
        std::cout << "C++ viewer picking contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
