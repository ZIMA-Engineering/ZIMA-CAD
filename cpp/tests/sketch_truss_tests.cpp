#include <zima/workspace/sketch_truss.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/document/component_source.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <chrono>
#include <cmath>
#include <iostream>

using namespace zima;
using namespace workspace::truss;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Truss check failed");}
void near(double a,double b){if(!(std::abs(a-b)<1e-8))throw std::runtime_error(std::to_string(a)+" vs "+std::to_string(b));}
Line line(std::string id,Point a,Point b){return {{"","part","sketch",id},a,b,"start","end"};}
void crossings(){
    const auto x=line("x",{0,0,0},{10,0,0}),y=line("y",{4,-2,0},{4,3,0});
    const auto mesh=split(std::vector{x,y});
    check(mesh.nodes.size()==5&&mesh.members.size()==4);near(mesh.members[0].end,.4);
    check(mesh.members[2].b==mesh.members[0].b);
    const auto separate=split(std::vector{x,y},false);
    check(separate.nodes.size()==4&&separate.members.size()==2);
    auto skew=y;skew.a.z=skew.b.z=1e-4;
    check(split(std::vector{x,skew}).members.size()==2);
    auto tee=y;tee.a={4,0,1e-7};
    check(split(std::vector{x,tee}).nodes.size()==4&&split(std::vector{x,tee}).members.size()==3);
    const auto diagonal=split(std::vector{line("a",{0,0,0},{2,2,2}),line("b",{0,2,2},{2,0,0})});
    check(diagonal.members.size()==4);near(diagonal.nodes[1].z,1);
    bool rejected=false;
    try{split(std::vector{x,line("overlap",{12,0,0},{9,0,0})});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected);
}
void tripod(){
    // Three legs on an equilateral base, apex free in all three directions.
    const Point top{0,0,1000};
    const auto h=500.*std::sqrt(3.);
    const auto m=split(std::vector{line("a",{1000,0,0},top),line("b",{-500,h,0},top),
                                   line("c",{-500,-h,0},top)});
    check(m.nodes.size()==4&&m.members.size()==3);
    const std::vector<Section> sections(3,{200000.,100.});
    std::vector<Condition> bc(4);
    for(auto i:{0,2,3})bc[i].fixed={true,true,true};
    bc[1].force_N[2]=-3000.;
    const auto vertical=solve(m,sections,bc);
    for(auto n:vertical.axial_N)near(n,-1000.*std::sqrt(2.));
    for(auto i:{0,2,3})near(vertical.reaction_N[i][2],1000.);
    bc[1].force_N={600.,-300.,-3000.};
    const auto spatial=solve(m,sections,bc);
    const double k=200000.*100./(1000.*std::sqrt(2.));
    for(int i=0;i<3;++i){
        near(spatial.displacement_mm[1][i],bc[1].force_N[i]/((i==2?1.5:.75)*k));
        near(spatial.reaction_N[0][i]+spatial.reaction_N[2][i]+spatial.reaction_N[3][i],-bc[1].force_N[i]);
    }
}
void triangle(const std::vector<SketchInput>& inputs){
    check(inputs.size()==2);
    std::vector<Line> lines;
    for(const auto& sk:inputs)lines.insert(lines.end(),sk.lines.begin(),sk.lines.end());
    const auto mesh=split(lines);
    check(mesh.nodes.size()==3&&mesh.members.size()==3);
    std::vector<Section> sections(3,{200000.,100.});
    std::vector<Condition> bc(3);
    bc[0].fixed={true,true,true};bc[1].fixed={false,true,true};bc[2].fixed[2]=true;
    bc[2].force_N[1]=-1000.;
    const auto result=solve(mesh,sections,bc);
    near(result.axial_N[0],500.);
    near(result.axial_N[1],-500.*std::sqrt(2.));near(result.axial_N[2],result.axial_N[1]);
    near(result.reaction_N[0][1],500.);near(result.reaction_N[1][1],500.);
    near(result.displacement_mm[1][0],.025);
    near(result.displacement_mm[2][1],-.0125-.025*std::sqrt(2.));
    bc[2].fixed[2]=false;
    bool unstable=false;
    try{solve(mesh,sections,bc);}catch(const std::domain_error&){unstable=true;}
    check(unstable);
}
void frames(){
    constexpr double E=200000.,G=80000.,L=1000.,Iy=100000.,Iz=250000.,J=140000.,M=250000.;
    auto model=[](const std::vector<Line>& lines){
        auto mesh=split(lines);
        auto d=bindings(lines,mesh,true);
        d.frame=true;
        for(auto& s:d.sections){
            s.young_MPa=E;s.area_mm2=450.;
            s.bending={G,Iy,Iz,J,0.};
        }
        d.joints[0].fixed=d.joints[0].rotation.fixed_rotation={true,true,true};
        return std::pair{mesh,d};
    };
    auto [mesh,d]=model({line("beam",{},{L,0,0})});
    auto& moment=d.joints[1].rotation.moment_Nmm;
    // Pure end couples have no shear or axial force.
    for(double sign:{-1.,1.}){
        moment={sign*M,sign*2*M,sign*3*M};
        const auto r=solve_frame(mesh,d);
        near(r.axial_N[0],0.);
        for(int i=0;i<3;++i){
            near(r.reaction_N[0][i],0.);
            near(r.reaction_Nmm[0][i],-moment[i]);
            near(r.end_moment_Nmm[0][0][i],-moment[i]);
            near(r.end_moment_Nmm[0][1][i],moment[i]);
        }
        near(r.rotation_rad[1][0],moment[0]*L/(G*J));
        near(r.rotation_rad[1][1],moment[1]*L/(E*Iy));
        near(r.rotation_rad[1][2],moment[2]*L/(E*Iz));
        near(r.displacement_mm[1][1],moment[2]*L*L/(2*E*Iz));
        near(r.displacement_mm[1][2],-moment[1]*L*L/(2*E*Iy));
    }
    moment={0.,0.,M};d.sections[0].bending.roll_deg=90.;
    near(solve_frame(mesh,d).rotation_rad[1][2],M*L/(E*Iy));
    moment={};d.joints[1].force_N[1]=100.;
    const auto force=solve_frame(mesh,d);
    near(force.displacement_mm[1][1],100.*L*L*L/(3*E*Iy));
    near(force.reaction_Nmm[0][2],-100.*L);
    d.joints[0].rotation.fixed_rotation[0]=false;
    bool rejected=false;
    try{(void)solve_frame(mesh,d);}catch(const std::domain_error&){rejected=true;}
    check(rejected);
    // Two members, offset in different global directions, one vertical.
    auto [corner,joint]=model({line("up",{},{0,0,L}),line("right",{0,0,L},{L,0,L})});
    joint.joints[2].rotation.moment_Nmm[2]=M;
    const auto r=solve_frame(corner,joint);
    near(r.rotation_rad[2][2],M*L/(E*Iz)+M*L/(G*J));
    near(r.reaction_Nmm[0][2],-M);
    near(r.end_moment_Nmm[0][1][0],M);
    near(r.end_moment_Nmm[1][1][2],M);
    auto [diag,space]=model({line("space",{},{300,400,1200})});
    for(int i=0;i<3;++i)space.joints[1].rotation.moment_Nmm[i]=M*Vector{3,4,12}[i]/13.;
    const auto torsion=solve_frame(diag,space);
    for(int i=0;i<3;++i){
        near(torsion.displacement_mm[1][i],0.);
        near(torsion.rotation_rad[1][i],space.joints[1].rotation.moment_Nmm[i]*1300/(G*J));
    }
}
void sources(){
    const auto calculations=kernel::body_calculation_count.load();
    auto part=document::PartDocument::create_default();
    auto base=sketcher::Sketch::create_default(),sides=sketcher::Sketch::create_default();
    static_cast<void>(base.add_segment(0,0,1000,0));
    static_cast<void>(base.add_segment(0,0,500,0,1e-6,true));
    static_cast<void>(sides.add_segment(0,0,500,500));
    static_cast<void>(sides.add_segment(500,500,1000,0));
    auto base_owner=document::PartDocument::create_sketch_container();
    auto sides_owner=document::PartDocument::create_sketch_container();
    base.owner_container_id=base_owner.id;sides.owner_container_id=sides_owner.id;
    part.history={base_owner,sides_owner};
    part.sketches={base,sides};
    document::BodyHistoryGraph graph;
    auto id=graph.create_body("Truss");
    for(const auto& owner:part.history)graph.insert({document::PartHistoryKind::Feature,owner.id});
    auto shifted=*graph.find(id);shifted.scope.placement.x=20;graph.update_body(shifted);
    part.set_body_history(graph);
    workspace::Workspace live;live.add_part(part);
    auto first=sketches(live,part.document_id,occurrences(live,part.document_id).at(0));
    triangle(first);near(first[0].lines[0].a.x,20.);
    auto top=assembly::AssemblyDocument::create_default();
    auto instance=[&]{return assembly::AssemblyDocument::create_part_occurrence("Truss",part.document_id,{},document::component_source(part,{}));};
    auto a=instance(),b=instance();a.placement.x=50;b.placement.y=100;b.placement.rotation_z=90;
    auto nested=assembly::AssemblyDocument::create_default();nested.components.push_back(b);live.add_assembly(nested);
    auto sub=assembly::AssemblyDocument::create_assembly_occurrence("Nested",nested.document_id,{},nested);
    sub.placement.rotation_z=90;sub.placement.y=30;
    top.components={a,sub};live.add_assembly(top);
    const auto candidates=occurrences(live,top.document_id);
    check(candidates.size()==2);
    auto placed=sketches(live,top.document_id,candidates[0]);triangle(placed);
    near(placed[0].lines[0].a.x,70.);
    auto rotated=sketches(live,top.document_id,candidates[1]);
    near(rotated[0].lines[0].a.x,-120.);near(rotated[0].lines[0].b.y,30.);
    check(rotated[0].lines[0].source.occurrence!=placed[0].lines[0].source.occurrence);
    check(kernel::body_calculation_count.load()==calculations);
    check(live.open_part(part.document_id)->session.document().sketches[0].serialized()==base.serialized());
    workspace::Workspace inactive;
    part.history[0].suppressed=true;
    inactive.add_part(part);
    const auto visible=sketches(inactive,part.document_id,occurrences(inactive,part.document_id).at(0));
    check(visible.size()==1&&visible.front().id==sides.id);
    workspace::Workspace layout;
    auto reference=assembly::AssemblyDocument::create_default();
    reference.insert_sketch(base,base_owner);reference.insert_sketch(sides,sides_owner);
    layout.add_assembly(reference);
    triangle(sketches(layout,reference.document_id,occurrences(layout,reference.document_id).at(0)));
}
}
int main(){
    try{
        const auto start=std::chrono::steady_clock::now();
        crossings();tripod();frames();sources();
        std::cout<<"Sketch truss checks (ms): "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
