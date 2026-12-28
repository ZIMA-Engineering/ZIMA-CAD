#include "surface_selection_fixture.hpp"
#include <zima/workspace/panel_blank.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/document/surface_thicken.hpp>
#include <zima/document/boundary_surface.hpp>
#include <zima/workspace/surface_thicken_operations.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/kernel/surface_results.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include "../app/surface_thicken_selection.hpp"
#include <BRepTools.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopoDS.hxx>
#include <BRep_Builder.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include <filesystem>
#include <sstream>
#include <iostream>
#include <numbers>
#include <set>
using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-4){if(std::abs(a-b)>tolerance)throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
kernel::BoundarySurfaceRequest rectangle(double height=0.) {
    kernel::BoundarySurfaceRequest r;r.region_id="region";
    const std::array<kernel::Vec3,4> p{{{0,0,height},{10,0,height},{10,20,height},{0,20,height}}};
    for(unsigned i=0;i<4;++i){auto& b=r.boundaries[i];r.source_owners[i]="source"+std::to_string(i);
        b.outer_profile=kernel::ExtrusionRequest::CurvedProfile{{kernel::ExtrusionRequest::LineCurve{p[i],p[(i+1)%4]}}};
        b.outer_edge_source_ids={"curve"};b.outer_vertex_source_ids={"a"};b.open_profile_end_id="b";b.direction={0,0,1};}
    return r;
}
std::set<std::string> identities(const kernel::BodyResult& result) {
    std::set<std::string> keys;
    for(const auto& face:result.mesh.original_references.triangle_references)if(face.owner_id=="thick")keys.insert("f:"+face.semantic_key);
    for(const auto& edge:result.mesh.original_references.edges)if(edge.reference.owner_id=="thick")keys.insert("e:"+edge.reference.semantic_key);
    for(const auto& point:result.mesh.original_references.points)if(point.reference.owner_id=="thick")keys.insert("v:"+point.reference.semantic_key);
    return keys;
}
void valid(const kernel::BodyResult& result,unsigned solid_count=1) {
    check(result.calculation_errors.empty(),"Thickening reported a calculation failure");
    const auto shape=kernel::read_calculated_body_shape(result);
    check(!shape.IsNull()&&BRepCheck_Analyzer(shape,true,false,true).IsValid(),"Thickening produced an invalid exact B-Rep");
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
    check(solids==solid_count&&result.volume>0.,"Thickening did not create the expected solids");
}
}
static void blank_estimates(){
    using namespace workspace::blank;
    using kernel::Vec3;
    auto surface=std::make_shared<kernel::ExactSurface>();
    surface->kind=kernel::ExactSurface::Kind::Sphere;surface->radius=100.;
    kernel::ExactSurfaceGeometry face;
    face.support=surface;face.u_min=-.6;face.u_max=.6;face.v_min=-.2;face.v_max=.2;
    const auto rectangle=[&](double u,double v){
        std::vector<kernel::BSplineGeometry> loop;
        const Vec3 points[]={{-u,-v,0},{u,-v,0},{u,v,0},{-u,v,0}};
        for(int i=0;i<4;++i){
            kernel::BSplineGeometry edge;
            edge.degree=1;edge.knots={0,0,1,1};edge.weights={1.,1.};
            edge.poles={points[i],points[(i+1)%4]};
            loop.push_back(edge);
        }
        face.trim_loops.push_back(std::move(loop));
    };
    rectangle(.6,.2);rectangle(.1,.05);
    const auto result=estimate(face);
    const auto& outline=result.contours.front();
    check(outline.size()==4&&result.contours.size()==2,"Blank lost a trim loop");
    near(outline[0].x,-60.);near(outline[1].x,60.);near(outline[0].y,-20.);near(outline[2].y,20.);
    near(result.max_edge_error,1./std::cos(.2)-1.,1.e-7);
    near(estimate(face,false,.5,-1.).contours.front()[1].x,59.4);
    face.reversed=true;
    near(estimate(face,false,.5,-1.).contours.front()[1].x,60.6);
    check(estimate(face,false,.3).max_edge_error>result.max_edge_error,"Off-centre spine had no effect");
    auto sketch=editable_sketch(result);
    check(sketch.segments.size()==8&&sketch.points.size()==8,"Expected two independently editable blank loops");
    check(sketcher::Sketch::from_serialized(sketch.serialized()).points==sketch.points,"Blank points changed at reload");
    surface->kind=kernel::ExactSurface::Kind::Cylinder;
    near(estimate(face).max_edge_error,0.,1.e-7);near(estimate(face,true).max_edge_error,0.,1.e-7);
    surface->kind=kernel::ExactSurface::Kind::Plane;
    near(estimate(face,true,.2).max_edge_error,0.,1.e-7);
    face.trim_loops.back().pop_back();
    bool invalid=false;try{static_cast<void>(estimate(face));}catch(const std::invalid_argument&){invalid=true;}
    check(invalid,"Blank accepted a broken trim loop");
}
int main(){try{
    blank_estimates();
    kernel::OcctKernel kernel;kernel::SurfaceThickenRequest request{{"surface","surface:from:region",{}},2.};
    std::set<std::string> keys;std::array<double,2> centers{};
    for(unsigned mode=0;mode<3;++mode) {
        request.side=static_cast<kernel::SurfaceThicknessSide>(mode);
        const std::vector<kernel::HistoryOperation> history{{"surface",rectangle()},{"thick",request}};
        const auto result=kernel.evaluate_history(history).back();valid(result);near(result.volume,400.);
        check(std::ranges::none_of(result.mesh.triangle_references,[](const auto& face){return face.surface_result;}),"The consumed surface remained in the calculated free-surface result");
        check(std::ranges::none_of(result.mesh.original_references.triangle_references,[](const auto& face){return face.owner_id=="thick"&&face.surface_result;}),"New solid original faces remained classified as surfaces");
        check(result.volume_integrals.has_value(),"Thickened solid lost mass properties");
        if(mode<2)centers[mode]=result.volume_integrals->centroid.z;else near(result.volume_integrals->centroid.z,0.);
        const auto ids=identities(result);check(ids.size()==26,"Thickening lost cap, wall, rim, longitudinal or point identities");
        if(keys.empty())keys=ids;else check(ids==keys,"Changing side renamed native children");
        const auto solid_edge=std::ranges::find_if(result.mesh.original_references.edges,[](const auto& edge){return edge.reference.owner_id=="thick"&&edge.reference.semantic_key.starts_with("thicken:longitudinal:");});
        check(solid_edge!=result.mesh.original_references.edges.end(),"New solid has no native edge for a dependent Fillet");
        auto rounded_history=history;rounded_history.push_back({"round",kernel::FilletRequest{{solid_edge->reference},0.2}});
        const auto rounded=kernel.evaluate_history(rounded_history).back();valid(rounded);
        check(rounded.volume<400.&&rounded.volume>399.,"Dependent Fillet failed on the thickened solid");
        kernel::OcctKernel cold;const auto rebuilt=cold.evaluate_history_incremental(history,kernel.evaluate_history(history)).back();
        valid(rebuilt);near(rebuilt.volume,400.);check(identities(rebuilt)==keys,"Cold topology lost its parent identities");
    }
    near(centers[0]+centers[1],0.);near(std::abs(centers[0]),1.);
    std::cout<<"Planar offsets and native children passed"<<std::endl;
    // Normal thickness is independently measured against an exact annular sector,
    // rather than approximating its volume as source area times thickness.
    kernel::ExtrusionRequest arc;arc.surface_result=true;arc.direction={0,0,10};arc.profile_region_id="arc-region";
    arc.outer_edge_source_ids={"arc"};arc.outer_vertex_source_ids={"p0"};arc.open_profile_end_id="p1";
    arc.outer_profile=kernel::ExtrusionRequest::CurvedProfile{{kernel::ExtrusionRequest::ArcCurve{{10,0,0},{10/std::sqrt(2.),10/std::sqrt(2.),0},{0,10,0}}}};
    request.face={"curve","generated:arc",{}};
    std::array<double,2> volumes{};
    for(unsigned mode=0;mode<3;++mode){request.side=static_cast<kernel::SurfaceThicknessSide>(mode);
        const auto result=kernel.evaluate_history({{"curve",arc},{"thick",request}}).back();valid(result);
        if(mode<2)volumes[mode]=result.volume;else near(result.volume,100*std::numbers::pi);
    }
    near(std::min(volumes[0],volumes[1]),90*std::numbers::pi);near(std::max(volumes[0],volumes[1]),110*std::numbers::pi);
    auto cylinder=arc;cylinder.open_profile_end_id.clear();cylinder.outer_edge_source_ids={"circle"};cylinder.outer_vertex_source_ids={"circle-point"};
    cylinder.outer_profile=kernel::ExtrusionRequest::CircleProfile{{0,0,0},10.};
    auto cylindrical_thickness=request;cylindrical_thickness.face={"cylinder","generated:circle",{}};std::array<double,2> cylinder_volumes{};
    for(unsigned mode=0;mode<3;++mode){cylindrical_thickness.side=static_cast<kernel::SurfaceThicknessSide>(mode);
        const auto result=kernel.evaluate_history({{"cylinder",cylinder},{"thick",cylindrical_thickness}}).back();valid(result);
        if(mode<2)cylinder_volumes[mode]=result.volume;else near(result.volume,400*std::numbers::pi);}
    near(std::min(cylinder_volumes[0],cylinder_volumes[1]),360*std::numbers::pi);near(std::max(cylinder_volumes[0],cylinder_volumes[1]),440*std::numbers::pi);
    std::cout<<"Curved and periodic-cylinder offsets passed"<<std::endl;
    auto spatial=rectangle();
    for(auto& boundary:spatial.boundaries){auto& line=std::get<kernel::ExtrusionRequest::LineCurve>(std::get<kernel::ExtrusionRequest::CurvedProfile>(boundary.outer_profile).curves[0]);
        if(line.start.x==10.&&line.start.y==20.)line.start.z=1.;if(line.end.x==10.&&line.end.y==20.)line.end.z=1.;}
    auto spatial_thickness=request;spatial_thickness.face={"patch","surface:from:region",{}};spatial_thickness.thickness=1.;
    for(unsigned mode=0;mode<3;++mode){spatial_thickness.side=static_cast<kernel::SurfaceThicknessSide>(mode);
        const auto result=kernel.evaluate_history({{"patch",spatial},{"thick",spatial_thickness}}).back();valid(result);check(result.volume>195.&&result.volume<205.,"Spatial patch thickness has an implausible volume");}
    // With one elevated corner, the normal along the straight x=0 edge
    // turns with y. Transport must follow the support even on a straight rail.
    {
        auto formed=spatial_thickness;formed.side=kernel::SurfaceThicknessSide::Second;
        const auto input=kernel.evaluate_history({{"patch",spatial},{"panel",formed}}).back();
        kernel::SurfaceThickenRequest turn;
        turn.hem.emplace();
        turn.hem->opening=75.;turn.hem->developed=6.;
        for(const auto& edge:input.mesh.edges){
            if(edge.parameter_seam||edge.points.size()<2||
                !std::ranges::all_of(edge.points,[](auto p){return std::abs(p.x)<1.e-6&&std::abs(p.z)<1.e-6;}))continue;
            for(const auto& ref:edge.edge_treatment_side_references)if(ref.semantic_key.starts_with("thicken:cap:start:")){
                turn.face={ref.owner_id,ref.semantic_key,{}};
                turn.hem->edge=edge.reference;
            }
        }
        check(turn.face.valid()&&turn.hem->edge.valid(),"Twisted panel has no rim");
        const auto result=kernel.evaluate_history({{"patch",spatial},{"panel",formed},{"hem",turn}}).back();
        valid(result);
        near(result.volume-input.volume,120.,.02);
        const auto tip=kernel::read_calculated_body_topology(result,{kernel::FaceReference{"hem","hem:tip",{}}});
        check(tip.referenced_shapes.front().size()==1,"Twisted tip identity");
        BRepAdaptor_Surface end(TopoDS::Face(tip.referenced_shapes.front().front()));
        // z=xy/200. Resolve the free end in the *local* tangent/normal basis
        // at each station. The land must be normal to the cut face at 75 deg.
        const double a=75.*std::numbers::pi/180.,length=6.-1.2*a;
        const double centre_x=-1.2*std::sin(a)-length*std::cos(a);
        const double centre_y=1.7-1.2*std::cos(a)+length*std::sin(a);
        double sign=0.,min_y=20.,max_y=0.;
        for(int i=0;i<=8;++i)for(int j=0;j<=8;++j){
            const auto p=end.Value(std::lerp(end.FirstUParameter(),end.LastUParameter(),i/8.),
                std::lerp(end.FirstVParameter(),end.LastVParameter(),j/8.));
            const double slope=p.Y()/200.,mag=std::hypot(1.,slope);
            const double x=(p.X()+p.Z()*slope)/mag,normal=(p.Z()-slope*p.X())/mag;
            if(sign==0.)sign=std::copysign(1.,normal);
            const double y=sign*normal;
            near(-(x-centre_x)*std::cos(a)+(y-centre_y)*std::sin(a),0.,turn.tolerance);
            check(std::hypot(x-centre_x,y-centre_y)<=.5+turn.tolerance,"Hem tip outside gauge");
            min_y=std::min(min_y,p.Y());max_y=std::max(max_y,p.Y());
        }
        near(min_y,0.);near(max_y,20.);
    }
    std::cout<<"Spatial B-spline offsets passed"<<std::endl;
    // Reversing the source orientation reverses First / Second, not stored mode.
    arc.direction={0,0,-10};request.side=kernel::SurfaceThicknessSide::First;
    const auto reversed=kernel.evaluate_history({{"curve",arc},{"thick",request}}).back();valid(reversed);near(reversed.volume,volumes[1]);
    request.face={"surface","surface:from:region",{}};request.side=kernel::SurfaceThicknessSide::Symmetric;
    const auto mixed=kernel.evaluate_history({{"surface",rectangle()},{"other",rectangle(30)},{"thick",request}}).back();valid(mixed);near(mixed.volume,400.);
    check(kernel::has_surface_results(mixed.mesh)&&std::ranges::any_of(mixed.mesh.triangle_references,[](const auto& f){return f.owner_id=="other"&&f.surface_result;}),"Thickening consumed an unrelated surface");
    auto source_edit=rectangle();
    for(auto& boundary:source_edit.boundaries){auto& line=std::get<kernel::ExtrusionRequest::LineCurve>(std::get<kernel::ExtrusionRequest::CurvedProfile>(boundary.outer_profile).curves[0]);
        if(line.start.x==10.)line.start.x=15.;if(line.end.x==10.)line.end.x=15.;}
    const auto resized=kernel.evaluate_history_incremental({{"surface",source_edit},{"thick",request}},kernel.evaluate_history({{"surface",rectangle()},{"thick",request}})).back();
    valid(resized);near(resized.volume,600.);check(identities(resized)==keys,"Source edit reused stale geometry or renamed native children");
    check(std::ranges::any_of(resized.mesh.original_references.points,[](const auto& p){return p.reference.owner_id=="thick"&&p.position.x>14.9;}),"Source edit reused a stale original-reference mesh");
    // A selected sheet adds material through the ordinary Boolean path. Contact
    // and overlap fuse; disconnected solids and unselected loose sheets remain.
    kernel::ExtrusionRequest box;box.outer_profile=kernel::ExtrusionRequest::PolygonProfile{{{0,0,0},{10,0,0},{10,20,0},{0,20,0}}};box.direction={0,0,4};
    box.profile_region_id="box-region";box.outer_edge_source_ids={"a","b","c","d"};box.outer_vertex_source_ids={"p0","p1","p2","p3"};
    auto add=request;add.side=kernel::SurfaceThicknessSide::First;
    const auto direction_probe=kernel.evaluate_history({{"surface",rectangle(4)},{"thick",add}}).back();
    if(direction_probe.volume_integrals->centroid.z<4.)add.side=kernel::SurfaceThicknessSide::Second;
    const auto touching=kernel.evaluate_history({{"box",box},{"surface",rectangle(4)},{"thick",add}}).back();valid(touching);near(touching.volume,1200.);
    const auto overlapping=kernel.evaluate_history({{"box",box},{"surface",rectangle(3)},{"thick",add}}).back();valid(overlapping);near(overlapping.volume,1000.);
    kernel::ShellRequest skin;skin.thickness=0.;
    skin.selected_faces=zima::test::retained_solid_faces(kernel.evaluate_history({{"box",box}}).back());
    check(skin.selected_faces.size()==6,"Expected the six faces of the test box");
    const auto skin_input=kernel.evaluate_history({{"box",box},{"skin",skin}});
    const auto face=std::ranges::find_if(skin_input.back().mesh.triangle_references,[](const auto& value){return value.owner_id=="skin"&&value.surface_result;});check(face!=skin_input.back().mesh.triangle_references.end(),"Skin test has no selectable surface");
    auto partial=request;partial.face=*face;
    const auto partial_skin=kernel.evaluate_history({{"box",box},{"skin",skin},{"thick",partial}}).back();valid(partial_skin);
    std::set<std::string> remaining_skin;
    for(const auto& value:partial_skin.mesh.triangle_references)if(value.owner_id=="skin"&&value.surface_result)remaining_skin.insert(value.semantic_key);
    check(remaining_skin.empty(),"Thickening a connected skin left unthickened sibling faces");
    // Selecting either patch of one sewn shell consumes the entire sheet.
    // Independent sheets stay surfaces and native children do not depend on
    // which patch was used as the selection anchor.
    auto adjacent=rectangle();
    for(auto& boundary:adjacent.boundaries) {
        auto& line=std::get<kernel::ExtrusionRequest::LineCurve>(std::get<kernel::ExtrusionRequest::CurvedProfile>(boundary.outer_profile).curves.front());
        line.start.x+=10.;line.end.x+=10.;
    }
    kernel::SurfaceSewingRequest sew;sew.faces={{"left","surface:from:region",{}},{"right","surface:from:region",{}}};
    const std::vector<kernel::HistoryOperation> sewn_history{{"left",rectangle()},{"right",adjacent},{"sewn",sew}};
    const auto sewn_input=kernel.evaluate_history(sewn_history);
    std::map<std::string,kernel::FaceReference> anchors;
    for(const auto& f:sewn_input.back().mesh.triangle_references)if(f.owner_id=="sewn")anchors.emplace(f.semantic_key,f);
    check(anchors.size()==2,"Sewn thickening fixture did not preserve two patches");
    app::SurfaceThickenSelection selected_shell(sewn_input.back().mesh,{});
    for(const auto& [name,anchor]:anchors)check(selected_shell.faces(anchor).size()==2,"Persisted shell selection omitted an adjacent sewn patch");
    std::set<std::string> sewn_keys;
    for(unsigned mode=0;mode<3;++mode)for(const auto& [name,anchor]:anchors) {
        auto history=sewn_history;auto whole=request;whole.face=anchor;whole.side=static_cast<kernel::SurfaceThicknessSide>(mode);
        history.push_back({"thick",whole});const auto result=kernel.evaluate_history(history).back();valid(result);near(result.volume,800.);
        check(std::ranges::none_of(result.mesh.triangle_references,[](const auto& f){return f.surface_result;}),"Sewn sibling remained a loose sheet after thickening");
        const auto ids=identities(result);if(sewn_keys.empty())sewn_keys=ids;else check(ids==sewn_keys,"Changing the selected sewn patch or side renamed thickening children");
        kernel::OcctKernel rebuilt_kernel;const auto rebuilt=rebuilt_kernel.evaluate_history_incremental(history,kernel.evaluate_history(history)).back();
        valid(rebuilt);near(rebuilt.volume,800.);check(identities(rebuilt)==ids,"Cold sewn-shell calculation changed native children");
    }
    auto corner=rectangle();const std::array<kernel::Vec3,4> corner_points{{{10,0,0},{10,20,0},{10,20,10},{10,0,10}}};
    for(unsigned i=0;i<4;++i)corner.boundaries[i].outer_profile=kernel::ExtrusionRequest::CurvedProfile{{kernel::ExtrusionRequest::LineCurve{corner_points[i],corner_points[(i+1)%4]}}};
    auto bent_history=sewn_history;bent_history[1].primitive=corner;
    const auto bent_input=kernel.evaluate_history(bent_history);
    auto whole=request;whole.face=*std::ranges::find_if(bent_input.back().mesh.triangle_references,[](const auto& f){return f.owner_id=="sewn";});
    std::array<double,3> bent_volumes{};
    for(unsigned mode=0;mode<3;++mode) {
        whole.side=static_cast<kernel::SurfaceThicknessSide>(mode);auto history=bent_history;history.push_back({"thick",whole});
        const auto result=kernel.evaluate_history(history).back();valid(result);bent_volumes[mode]=result.volume;
        check(result.volume>700&&result.volume<900,"Corner shell thickening did not cover both sheets");
    }
    near(bent_volumes[0]+bent_volumes[1],1600.);near(bent_volumes[2],800.);
    std::cout<<"Connected skin and sewn-shell offsets passed"<<std::endl;
    const auto invalid=[&](auto bad){bool rejected=false;try{static_cast<void>(kernel.evaluate_history({{"surface",rectangle()},{"thick",bad}}));}catch(const std::exception&){rejected=true;}check(rejected,"Invalid thickening was accepted");};
    auto bad=request;bad.thickness=0.;invalid(bad);bad.thickness=-1.;invalid(bad);bad=request;bad.face.semantic_key="missing";invalid(bad);bad=request;bad.side=static_cast<kernel::SurfaceThicknessSide>(3);invalid(bad);
    // Native history, exact save/reopen, prerequisites, no-op and atomic Undo/Redo.
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Thickening"));part.set_body_history(graph);
    auto sketch=sketcher::Sketch::create_default();auto owner=document::PartDocument::create_sketch_container();sketch.owner_container_id=owner.id;
    auto surface=document::create_boundary_surface();const std::array<std::array<double,4>,4> lines{{{0,0,10,0},{10,0,10,20},{10,20,0,20},{0,20,0,0}}};
    for(unsigned i=0;i<4;++i)surface.boundary_surface.boundaries[i]={owner.id,sketch.add_segment(lines[i][0],lines[i][1],lines[i][2],lines[i][3])};
    for(const auto& f:{owner,surface}){part.insert_history_entry(document::PartHistoryKind::Feature,f.id);part.history.push_back(f);}part.sketches.push_back(sketch);part.resolve_constructions();
    workspace::Workspace live;live.add_part(part,kernel.evaluate_history(part.kernel_operations()));live.activate(part.document_id);
    auto feature=document::create_surface_thicken();feature.surface_thicken={{surface.id,"surface:from:"+surface.feature_id,{}},2.,kernel::SurfaceThicknessSide::Symmetric};
    check(workspace::commit_surface_thicken(live,kernel,part.document_id,feature),"Native thickening did not commit");
    auto* state=live.open_part(part.document_id);const auto before=state->session.document().serialized();
    const auto native_volume=[&] {
        auto result=state->session.calculated_boundaries().back();
        kernel.ensure_body_properties(result);return result.volume;
    };
    check(!workspace::commit_surface_thicken(live,kernel,part.document_id,feature)&&before==state->session.document().serialized(),"Unchanged thickening created a transaction");
    near(native_volume(),400.);
    check(workspace::part_history_dependencies(state->session.document()).contains({surface.id,feature.id}),"Thickening lost its prerequisite");
    check(!state->session.document().dimension_identifiers.identifier(feature.id,"parameter:thickness").empty(),"Thickening thickness has no dimension identity");
    const auto family=workspace::family_references(live,part.document_id);
    check(std::ranges::any_of(family,[&](const auto& value){return value.binding.owner_id==feature.id&&value.binding.semantic_key=="parameter:thickness";}),"Family did not expose thickening thickness");
    auto changed=feature;changed.surface_thicken.thickness=3.;check(workspace::commit_surface_thicken(live,kernel,part.document_id,changed),"Thickness edit did not commit");near(native_volume(),600.);
    check(workspace::step_part_document_history(live,part.document_id,false),"Thickness Undo failed");near(native_volume(),400.);
    check(workspace::step_part_document_history(live,part.document_id,true),"Thickness Redo failed");near(native_volume(),600.);
    changed.surface_thicken.thickness=3.5;changed.value_locks.insert("thickness");
    check(workspace::commit_surface_thicken(live,kernel,part.document_id,changed),"Edited thickness could not be locked on the same confirmation");
    near(native_volume(),700.);
    const auto locked_family=workspace::family_references(live,part.document_id);
    check(std::ranges::none_of(locked_family,[&](const auto& value){return value.binding.owner_id==feature.id&&value.binding.semantic_key=="parameter:thickness";}),"Family offered a locked thickness");
    auto locked_edit=changed;locked_edit.surface_thicken.thickness=4.;bool lock_rejected=false;
    try{static_cast<void>(workspace::commit_surface_thicken(live,kernel,part.document_id,locked_edit));}catch(const std::exception&){lock_rejected=true;}
    check(lock_rejected,"Locked native thickness could be changed");
    const auto path=std::filesystem::temp_directory_path()/"zima-surface-thicken.prtz";state->session.document().save(path,state->session.calculated_boundaries());std::vector<kernel::BodyResult> cache;
    const auto reopened=document::PartDocument::load(path,&cache);std::filesystem::remove(path);
    check(reopened.find_container(feature.id)->surface_thicken==changed.surface_thicken,"Native side or thickness did not round trip");
    kernel::OcctKernel cold;const auto rebuilt=cold.evaluate_history_incremental(reopened.kernel_operations(),cache).back();valid(rebuilt);near(rebuilt.volume,700.);
    auto panel=feature;
    panel.surface_thicken.sheet_panel=true;
    bool symmetric=false;
    try{document::validate_surface_thicken_parameters(panel.surface_thicken);}
    catch(const std::invalid_argument&){symmetric=true;}
    check(symmetric,"A sheet panel must preserve the design face");
    panel.surface_thicken.side=kernel::SurfaceThicknessSide::Second;
    workspace::Workspace panels;
    panels.add_part(part,kernel.evaluate_history(part.kernel_operations()));
    panels.activate(part.document_id);
    check(workspace::commit_surface_thicken(panels,kernel,part.document_id,panel),"Sheet panel failed");
    const auto& panel_session=panels.open_part(part.document_id)->session;
    panel_session.document().save(path,panel_session.calculated_boundaries());
    const auto stored_panel=document::PartDocument::load(path);
    std::filesystem::remove(path);
    check(stored_panel.find_container(panel.id)->surface_thicken==panel.surface_thicken,"Panel side lost");
    const auto solid=cold.evaluate_history(stored_panel.kernel_operations()).back();
    valid(solid);near(solid.volume,400.);
    check(!workspace::commit_surface_thicken(panels,kernel,part.document_id,panel),"Unchanged panel committed");
    check(workspace::step_part_document_history(panels,part.document_id,false)&&!panel_session.document().find_container(panel.id),"Panel Undo");
    check(workspace::step_part_document_history(panels,part.document_id,true)&&panel_session.document().find_container(panel.id)->surface_thicken.sheet_panel,"Panel Redo");
    // Use the output skin of Sheet from Surface directly. A translated
    // master panel must still find its own edge when regenerated.
    const auto* panel_input=workspace::calculated_operation_input(panel_session);
    check(panel_input,"Missing panel calculation boundary");
    const auto& mesh=panel_input->mesh;
    auto fold=document::create_surface_thicken();
    auto& params=fold.surface_thicken;
    params.thickness=2.;
    params.hem.emplace();
    params.hem->stage=3;params.hem->developed=8.;
    for(const auto& edge:mesh.edges){
        if(edge.parameter_seam||edge.points.size()<2||edge.edge_treatment_side_references.size()!=2)continue;
        if(!std::ranges::all_of(edge.points,[](auto p){return std::abs(p.x)<1.e-6&&std::abs(p.z)<1.e-6;}))continue;
        for(const auto& ref:edge.edge_treatment_side_references){
            const auto face=std::ranges::find(mesh.triangle_references,ref);
            if(face==mesh.triangle_references.end()||!face->surface||std::abs(face->surface->axis.z)<.999)continue;
            params.face={ref.owner_id,ref.semantic_key,{}};
            params.hem->edge=edge.reference;
        }
    }
    check(params.face.valid()&&params.hem->edge.valid(),"Thickened panel has no eligible rim");
    check(workspace::commit_surface_thicken(panels,kernel,part.document_id,fold),"Hem on sheet panel failed");
    auto folded=panel_session.calculated_boundaries().back();
    kernel.ensure_body_properties(folded);valid(folded);near(folded.volume,720.);
    panel_session.document().save(path,panel_session.calculated_boundaries());
    auto restored=document::PartDocument::load(path);
    std::filesystem::remove(path);
    check(restored.find_container(fold.id)->surface_thicken==params,"Hem attachment lost on reopening");
    for(auto& p:restored.sketches.front().points)p.x+=3.;
    restored.resolve_constructions();
    auto shifted=cold.evaluate_history(restored.kernel_operations()).back();
    cold.ensure_body_properties(shifted);valid(shifted);near(shifted.volume,720.);
    check(workspace::step_part_document_history(panels,part.document_id,false)&&!panel_session.document().find_container(fold.id),"Hem Undo");
    check(workspace::step_part_document_history(panels,part.document_id,true)&&panel_session.document().find_container(fold.id)->surface_thicken==params,"Hem Redo");
    changed.surface_thicken.face.semantic_key="missing";bool rejected=false;try{static_cast<void>(workspace::commit_surface_thicken(live,kernel,part.document_id,changed));}catch(const std::exception&){rejected=true;}
    check(rejected&&state->session.document().serialized()==reopened.serialized(),"Invalid edit changed native history");
    std::cout<<"Surface thickening: exact planes and curved offsets, all sides, native ancestry, context, persistence, no-op and Undo/Redo passed\n";
    return EXIT_SUCCESS;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return EXIT_FAILURE;}}
