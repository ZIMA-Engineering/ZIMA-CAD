#include <zima/workspace/sketch_truss.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/document/component_source.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <chrono>
#include <numbers>
#include <cmath>
#include <iostream>

using namespace zima;
using namespace workspace::truss;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Truss check failed");}
void near(double a,double b){if(!(std::abs(a-b)<1e-8))throw std::runtime_error(std::to_string(a)+" vs "+std::to_string(b));}
Line line(std::string id,Point a,Point b){return {{"","part","sketch",id},a,b,"start","end"};}
void thermal(){
    const std::vector lines{line("heated",{0,0,0},{2000,0,0})};
    const auto mesh=split(lines);
    auto d=bindings(lines,mesh,true);
    d.frame=true;auto& m=d.sections.front();
    m.young_MPa=200000;m.area_mm2=100;m.bending={80000,1000,1000,1000,0};
    d.joints[0].fixed={true,true,true};d.joints[0].rotation.fixed_rotation={true,true,true};
    for(double dt:{50.,-50.,0.})for(bool fixed:{false,true})for(double F:{0.,400.}){
        m.temperature={dt,12e-6};
        d.joints[1].fixed={fixed,true,true};d.joints[1].force_N[0]=F;
        const double free=2000.*12.e-6*dt;
        const auto verify=[&](const Result& r){
            const double n=fixed?-10000.*free:F;
            near(r.displacement_mm[1][0],fixed?0.:free+F/10000.);
            near(r.axial_N[0],n);near(r.reaction_N[0][0],-n);near(r.reaction_N[1][0],n-F);
        };
        verify(solve_frame(mesh,d));
        verify(solve(mesh,std::array{Section{200000,100,m.temperature}},
            std::array{Condition{d.joints[0].fixed,{}},Condition{d.joints[1].fixed,d.joints[1].force_N}}));
    }
}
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
    // A pin at the loaded end gives the cantilever deflection and no end couple.
    for(bool reverse:{false,true}){
        auto beam=mesh;
        auto released=d;
        if(reverse){
            std::swap(beam.members[0].a,beam.members[0].b);
            std::swap(released.sections[0].first,released.sections[0].second);
        }
        released.joints[1].rotation.hinged=true;
        const auto free=solve_frame(beam,released);
        near(free.displacement_mm[1][1],force.displacement_mm[1][1]);
        near(free.reaction_Nmm[0][2],-100.*L);
        for(double v:free.end_moment_Nmm[0][reverse?0:1])near(v,0.);
        released.joints[1].rotation.moment_Nmm[2]=M;
        bool invalid=false;
        try{(void)solve_frame(beam,released);}catch(const std::invalid_argument&){invalid=true;}
        check(invalid);
    }
    auto axial=d;
    axial.joints[0].rotation={};
    for(auto& j:axial.joints)j.rotation.hinged=true;
    axial.joints[1].fixed={false,true,true};
    axial.joints[1].force_N={100.,0.,0.};
    const auto pin=solve_frame(mesh,axial);
    near(pin.displacement_mm[1][0],100.*L/(E*450.));
    near(pin.axial_N[0],100.);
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
void curves(){
    constexpr double pi=std::numbers::pi;
    auto arc=line("arc",{100,0,0},{-100,0,0});
    arc.arc={{},{0,0,1},pi};
    const auto crossing=line("cross",{0,50,0},{0,150,0});
    auto m=split(std::vector{arc,crossing});
    check(m.members.size()==4&&m.nodes.size()==5);
    near(m.members[0].arc.sweep,pi/2);near(m.nodes[1].y,100);
    check(split(std::vector{arc,crossing},false).members.size()==2);
    check(split(std::vector{arc,line("t",{0,100,0},{0,150,0})},false).members.size()==3);
    check(split(std::vector{arc,line("tan",{-150,100,0},{150,100,0})}).members.size()==4);
    check(split(std::vector{arc,line("skew",{0,100,-50},{0,100,50})}).members.size()==4);
    auto other=line("arc2",{200,0,0},{0,0,0});
    other.arc={{100,0,0},{0,0,1},pi};
    auto pair=split(std::vector{arc,other});
    check(pair.members.size()==4);near(pair.nodes[1].x,50);near(pair.nodes[1].y,50*std::sqrt(3.));
    other.a={0,0,100};other.b={0,0,-100};other.arc={{},{-1,0,0},pi};
    check(split(std::vector{arc,other}).members.size()==4);
    other=arc;other.source.segment="overlap";
    bool rejected=false;
    try{split(std::vector{arc,other});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected);
    // Quarter-circle cantilever under a pure couple. Integrate curvature
    // and the rotated tangent along the exact centreline for comparison.
    arc.b={0,100,0};arc.arc.sweep=pi/2;
    const auto input=std::vector{arc};
    m=split(input);
    check(m.members.size()==1&&m.nodes.size()==2);
    auto d=bindings(input,m,true);d.frame=true;
    d.sections[0].bending={81000.,4000.,1200.,1000.,0.};
    d.joints[0].fixed=d.joints[0].rotation.fixed_rotation={true,true,true};
    d.joints[1].rotation.moment_Nmm[2]=1000.;
    const auto saved=document::read_truss(document::truss_json(d,false),false,true,true);
    check(bindings(input,m,true,&*saved)==d);
    constexpr double k=1000./(210000.*1200.);
    double last=1.;
    for(double angle:{15.,7.5,2.5}){
        const auto r=solve_frame(m,d,angle);
        const auto error=std::abs(r.rotation_rad[1][2]/(k*100*pi/2)-1.);
        const auto dx=std::abs(r.displacement_mm[1][0]/(-k*10000*(pi/2-1))-1.);
        const auto dy=std::abs(r.displacement_mm[1][1]/(-k*10000)-1.);
        const auto peak=std::max({error,dx,dy});
        std::cout<<"Arc step "<<angle<<" deg, maximum relative error "<<peak<<"\n";
        check(peak<last/2);last=peak;
        check(r.displacement_mm.size()==2&&r.axial_N.size()==1&&r.arc_displacements[0].size()>=7);
        check(std::abs(r.axial_N[0])<1e-5&&std::abs(r.reaction_Nmm[0][2]+1000)<1e-4);
    }
    check(last<.0005);
    auto big=arc;
    big.a={7000,0,0};big.b={5000,2000,0};big.arc.center={5000,0,0};
    auto heavy=d;
    heavy.sections[0].area_mm2=1321.022;
    heavy.sections[0].bending={81000,3177533.9,276681.85,17400,30};
    heavy.joints[1].rotation.moment_Nmm[2]=100000;
    const auto full=solve_frame(split(std::vector{big}),heavy);
    for(int i=0;i<3;++i){
        check(std::abs(full.reaction_N[0][i])<.00001);
        check(std::abs(full.reaction_Nmm[0][i]+heavy.joints[1].rotation.moment_Nmm[i])<.01);
    }
    auto transverse=d;
    transverse.joints[1].rotation.moment_Nmm={};
    transverse.joints[1].force_N={120.,-80.,6.};
    const auto loaded=solve_frame(m,transverse);
    check(std::abs(loaded.axial_N[0]+200./std::sqrt(2.))<1e-5);
    // M = -(B-A) x F at the fixed end, in axes (+Y, -X, +Z).
    const Vector fixed{-600.,600.,4000.};
    for(int k=0;k<3;++k)check(std::abs(loaded.end_moment_Nmm[0][0][k]-fixed[k])<.001);
    std::swap(arc.a,arc.b);arc.arc.sweep*=-1;
    const auto reversed=split(std::vector{arc});
    near(on_path(arc.a,arc.b,arc.arc,.5).x,100/std::sqrt(2.));
    check(std::abs(solve_frame(reversed,d).rotation_rad[1][2]/(k*100*pi/2)-1.)<.0001);
    // Local transverse axis follows the curve through a vertical tangent.
    arc.a={0,0,100};arc.b={100,0,0};arc.arc={{},{0,1,0},-3*pi/2};
    d.joints[1].rotation.moment_Nmm={0,1000,0};
    const auto vertical=solve_frame(split(std::vector{arc}),d);
    check(std::abs(vertical.rotation_rad[1][1]/(k*1200/4000*100*3*pi/2)-1.)<.0001);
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
    auto curved=part;
    auto& arch=curved.sketches[0];
    arch.segments.clear();arch.points.clear();
    const auto curve=arch.add_arc(0,0,0,100,100,0,false,1e-6,true);
    (void)arch.add_arc(0,0,100,0,0,100,true);
    workspace::Workspace arcWorld;
    arcWorld.add_part(curved);
    auto positioned=assembly::AssemblyDocument::create_default();
    auto instanceArc=assembly::AssemblyDocument::create_part_occurrence("Arc",curved.document_id,{},document::component_source(curved,{}));
    instanceArc.placement.rotation_x=90;instanceArc.placement.x=70;
    positioned.components.push_back(instanceArc);arcWorld.add_assembly(positioned);
    auto src=sketches(arcWorld,positioned.document_id,occurrences(arcWorld,positioned.document_id).at(0));
    check(src[0].lines.size()==1);
    const auto& segment=src[0].lines[0];
    check(segment.source.segment==curve);
    // The Sketcher canonicalizes clockwise input by swapping endpoints.
    near(segment.arc.sweep,std::numbers::pi/2);near(segment.arc.center.x,90.);
    near(segment.b.z,100);near(segment.arc.normal.y,-1);
    check(split(src[0].lines).members.size()==1);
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
        thermal();crossings();tripod();frames();curves();sources();
        std::cout<<"Sketch truss checks (ms): "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
