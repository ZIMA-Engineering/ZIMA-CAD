#include "wire_fem_results.hpp"
#include "wire_load_cycle.hpp"
#include <zima/workspace/truss_modes.hpp>
#include <zima/document/member_profile.hpp>
#include <zima/document/material_library.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/mechanisms/load_history.hpp>
#include <zima/workspace/workspace.hpp>
#include <algorithm>
#include <cmath>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/component_source.hpp>
#include <QApplication>
#include <QFileInfo>
#include <QTemporaryDir>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>

using namespace zima;
using namespace workspace::truss;
namespace fs=std::filesystem;
namespace {
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class Action> void rejected(Action action){
    try{action();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid inputs were accepted");
}
void profile_properties(){
    using document::section_math::properties;
    document::TrussProfile p;
    p.loops={{{10000,30000},{10010,30000},{10010,30020},{10000,30020}}};
    properties(p);
    auto close=[](double a,double b){return std::abs(a-b)<1e-8*std::max(1.,std::abs(b));};
    check(close(p.area_mm2,200)&&close(p.iy_mm4,200*400./12)&&close(p.iz_mm4,200*100./12)&&
          p.principal_deg==0&&close(p.loops[0][0].y,-5)&&close(p.loops[0][0].z,-10),"Rectangle tensor");
    for(auto& q:p.loops.front()){
        const auto y=q.y,z=q.z;
        q.y=y*std::cos(.42)-z*std::sin(.42);
        q.z=y*std::sin(.42)+z*std::cos(.42);
    }
    properties(p);
    check(close(p.principal_deg,.42*180/std::numbers::pi)&&close(p.iy_mm4,200*400./12)&&
          close(p.iz_mm4,200*100./12),"Rotated rectangle axes");
    const auto pi=std::numbers::pi;
    p.loops={{{12,3,2,3,2*pi}},{{10,3,2,3,-2*pi}}};
    properties(p);
    check(close(p.area_mm2,36*pi)&&close(p.iy_mm4,(10000-4096)*pi/4)&&close(p.iy_mm4,p.iz_mm4),"Hollow circle");
    const auto root=fs::path(QFileInfo(__FILE__).absolutePath().toStdWString())/"../..";
    auto part=document::PartDocument::load(root/"config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/11-I-SECTIONS/02-IPE/IPE-EN10365-120-L200.prtz");
    const auto ipe=document::read_member_profile(part,"IPE 120");
    std::cerr<<"IPE 120 "<<ipe.area_mm2<<" "<<ipe.iy_mm4<<" "<<ipe.iz_mm4<<"\n";
    check(ipe.loops.size()==1&&std::abs(ipe.area_mm2-1321)<2&&
          std::abs(std::max(ipe.iy_mm4,ipe.iz_mm4)-3178000)<8000&&
          std::abs(std::min(ipe.iy_mm4,ipe.iz_mm4)-276700)<1500,"IPE 120 section");
}
FrameResult solve_cables(const Mesh& mesh,Definition d,const CableForces& cables,double angle=2.5){
    for(auto [i,force]:cables)d.sections.at(i).cable_initial_N=force;
    return d.frame?solve_frame(mesh,d,angle):app::wire_results::solve_study(mesh,d);
}
void check_member_mass(){
    using namespace app::wire_results;
    const std::array lines{Line{{"","","bar","line"},{0,0,0},{1000,0,0},"a","b"}};
    const auto mesh=split(lines);
    auto d=bindings(lines,mesh,true);
    d.joints[0].fixed={true,true,true};
    d.joints[1].fixed={false,true,true};
    d.sections[0].area_mm2=100.;
    MaterialInput{{"Al",2700.,26000.,false},70000.,23.e-6}.assign(d.sections[0]);
    d.joints[1].mass_kg=1.;
    const auto near=[](double a,double b){return std::abs(a-b)<1.e-9*std::max(1.,std::abs(b));};
    const auto m=mass_summary(mesh,d);
    check(near(m.kg(7850.),1.27)&&near(m.centroid_mm(1.).x,1135./1.27),"Member and point mass moments");
    const auto f=std::sqrt(7000.e3/(1.+.27/3.))/(2.*std::numbers::pi);
    for(double rho:{1000.,7850.}){
        const auto modes=natural_modes(mesh,d,rho);
        check(near(modes.mass_kg,1.27)&&near(modes.modes.at(0).frequency_Hz,f),"Point inertia without gravity");
        const auto basis=harmonic_basis(mesh,d,rho);
        std::vector<Vector> forces(2);
        forces[1][0]=42.;
        check(near(HarmonicLoad(basis,forces).at(f,.02).peak_mm,42./(7000.*.04)),"Point mass resonance");
    }
    d.gravity={true,7850.,3.71,0.,0.};
    const auto result=solve_study(mesh,d);
    check(near(result.reaction_N[0][0],-1.27*3.71)&&near(result.displacement_mm[1][0],1.135*3.71/7000.),
          "Independent point and member weight");
    std::cout<<"Point mass fixture 1.27 kg, "<<f<<" Hz\n";
}

void check_gravity(){
    using namespace app::wire_results;
    const auto near=[](double a,double b){return std::abs(a-b)<1.e-9*std::max(1.,std::abs(b));};
    const std::array lines{Line{{"","","bar","line"},{0,0,0},{1000,0,0},"a","b"}};
    const auto mesh=split(lines);
    auto d=bindings(lines,mesh,true);
    d.joints[0].fixed=d.joints[1].fixed={true,true,true};
    constexpr double E=210000.,A=100.,L=1000.,I=1000.,kg=.785;
    auto& section=d.sections[0];
    section.young_MPa=E;section.area_mm2=A;
    auto& g=d.gravity;
    check(!g.enabled&&near(member_mass_kg(mesh,d),kg),"Default gravity and mass");
    g.enabled=true;
    for(const double acceleration:{9.80665,3.71,1.62,4.56789}){
        g.acceleration_m_s2=acceleration;
        const double W=kg*acceleration;
        for(double az:{0.,90.,180.,-90.,390.})for(double el:{-90.,-30.,0.,90.}){
            g.azimuth_deg=az;g.elevation_deg=el;
            const auto r=solve_study(mesh,d);
            const auto a=az*std::numbers::pi/180.,b=el*std::numbers::pi/180.;
            const Vector expected{std::cos(a)*std::cos(b),std::sin(a)*std::cos(b),std::sin(b)};
            for(int i=0;i<3;++i)for(auto reaction:r.reaction_N)
                check(near(reaction[i],-.5*W*expected[i]),"Truss half-weight and axis angles");
            check(near(member_mass_kg(mesh,d),kg),"Acceleration changed mass");
        }
    }
    g={true,7850.,9.80665,-90.,0.};
    const auto W=kg*g.acceleration_m_s2;
    const auto scale=W*L*L*L/(384.*E*I);
    d.frame=true;section.bending={81000.,I,I,1500.,0.};
    for(int mask=0;mask<4;++mask){
        for(int i=0;i<2;++i){
            auto& rot=d.joints[i].rotation;
            rot.hinged=mask&(1<<i);
            rot.fixed_rotation.fill(!rot.hinged);
        }
        const auto r=solve_frame(mesh,d);
        const auto mid=sample(mesh,r,{true,0,.5});
        const auto left=mask==1?.375:mask==2?.625:.5;
        check(near(r.reaction_N[0][1],W*left)&&near(r.reaction_N[1][1],W*(1-left))&&
              near(r.reaction_Nmm[0][2],mask&1?0.:W*L/(mask?8.:12.))&&
              near(r.reaction_Nmm[1][2],mask&2?0.:-W*L/(mask?8.:12.)),"Uniform beam load with releases");
        check(near(mid.y,-scale*(mask==3?5.:mask?2.:1.))&&near(mid.x,0.)&&near(mid.z,0.),"Uniform load midpoint");
        check(near(r.end_moment_Nmm[0][0][2],r.reaction_Nmm[0][2]),"End moment with weight");
    }
    d.joints[0].rotation={};d.joints[0].rotation.fixed_rotation.fill(true);
    d.joints[1].rotation={};d.joints[1].fixed={};
    const auto tip=solve_frame(mesh,d);
    check(near(tip.displacement_mm[1][1],-48*scale)&&near(tip.reaction_Nmm[0][2],W*L/2.),"Cantilever body force");
    d.joints[1].force_N={0.,-50.,0.};
    LoadResponses replay(mesh,d,ForceGroups::make(mesh,d,-1).value());
    const auto unloaded=sample(mesh,replay.evaluate(0.,0.),{true,0,.25});
    check(near(unloaded.y,sample(mesh,tip,{true,0,.25}).y),"Gravity varies with load program");
    g.azimuth_deg=0.;d.joints[1].force_N={};
    const auto axial=solve_frame(mesh,d);
    check(near(axial.axial_N[0],W*.5)&&near(sample(mesh,axial,{true,0,.5}).x,.375*W*L/(E*A)),
          "Distributed axial weight");
    g.acceleration_m_s2=0.;rejected([&]{solve_frame(mesh,d);});
}
void check_cables(){
    // Two equal 1 m spans. The centre joint is free along X only.
    const std::array lines{
        Line{{"","","bar","left"},{0,0,0},{1000,0,0},"a","b"},
        Line{{"","","bar","right"},{1000,0,0},{2000,0,0},"b","c"}};
    const auto mesh=split(lines);
    auto d=bindings(lines,mesh,true);
    d.joints[0].fixed=d.joints[2].fixed={true,true,true};
    d.joints[1].fixed={false,true,true};
    const double k=210000.*100./1000.;
    const CableForces both{{0,0.},{1,0.}};
    for(double force:{-1000.,1000.}){
        d.joints[1].force_N[0]=force;
        const auto result=solve_cables(mesh,d,both);
        const auto pulling=force>0?0:1;
        check(std::abs(result.displacement_mm[1][0]-force/k)<1.e-12&&
              std::abs(result.axial_N[pulling]-1000.)<1.e-8&&result.axial_N[1-pulling]==0.&&
              std::abs(result.reaction_N[2*pulling][0]+force)<1.e-8,"Tension only and load reversal");
        const auto taut=solve_cables(mesh,d,{{0,700.},{1,700.}});
        check(std::abs(taut.displacement_mm[1][0]-.5*force/k)<1.e-12&&
              std::abs(taut.axial_N[pulling]-1200.)<1.e-8&&
              std::abs(taut.axial_N[1-pulling]-200.)<1.e-8,"Initial cable tension");
    }
    const auto mixed=solve_cables(mesh,d,{{1,0.}});
    check(mixed.axial_N[1]==0.&&std::abs(mixed.axial_N[0]-1000.)<1.e-9,"Mixed bar and cable");
    d.joints[1].fixed[0]=true;
    d.sections[1].temperature={10.,1.e-5};
    check(solve_cables(mesh,d,{{1,500.}}).axial_N[1]==0.,"Slack from thermal expansion");
    check(std::abs(solve_cables(mesh,d,{{1,2500.}}).axial_N[1]-400.)<1.e-9,"Thermal prestress");
    auto unilateral=d;
    unilateral.sections[0].cable_initial_N=0.;
    rejected([&]{natural_modes(mesh,unilateral,7850.);});
    rejected([&]{harmonic_basis(mesh,unilateral,7850.);});
    rejected([&]{app::wire_results::LoadResponses test(mesh,unilateral,{});});
    rejected([&]{solve_cables(mesh,d,{{0,-1.}});});
    rejected([&]{solve_cables(mesh,d,{{2,0.}});});
    rejected([&]{solve_cables(mesh,d,{{0,std::numeric_limits<double>::quiet_NaN()}});});
    d.sections[1].temperature={};
    d.joints[1].fixed[0]=false;
    d.joints[2].fixed[0]=false;
    d.joints[2].force_N[0]=-2000.;
    rejected([&]{solve_cables(mesh,d,both);}); // Loss of the only load path.
}
void check_natural_modes(){
    const std::array lines{Line{{"","","bar","line"},{0,0,0},{1000,0,0},"a","b"}};
    const auto mesh=split(lines);
    auto d=bindings(lines,mesh,true);
    d.joints[0].fixed={true,true,true};
    d.joints[1].fixed={false,true,true};
    const double rho=7850.,E=210000.,A=100.,I=1000.,L=1000.,pi=std::numbers::pi;
    const auto axial=natural_modes(mesh,d,rho);
    const auto expected=std::sqrt(3.*E/(rho*1.e-12*L*L))/(2*pi);
    check(axial.modes.size()==1&&std::abs(axial.mass_kg-.785)<1.e-10&&
          std::abs(axial.modes.front().frequency_Hz/expected-1.)<1.e-10,"Axial bar consistent mass");
    const auto basis=harmonic_basis(mesh,d,rho);
    std::vector<Vector> forces(2);
    forces[1][0]=42.;
    const HarmonicLoad load(basis,forces);
    const auto u=42.*L/(E*A);
    check(std::abs(load.at(0.,.02).peak_mm-u)<1.e-12,"Static flexibility");
    for(double z:{.001,.02,.1}){
        const auto resonant=load.at(expected,z);
        const auto peak=load.sweep(z).maximum;
        check(std::abs(resonant.cosine.displacement_mm[1][0])<1.e-10&&
              std::abs(resonant.sine.displacement_mm[1][0]-u/(2*z))<1.e-10,"Quadrature at resonance");
        check(std::abs(peak.Hz/expected-std::sqrt(1.-2*z*z))<1.e-7&&
              std::abs(peak.mm-u/(2*z*std::sqrt(1-z*z)))<1.e-9,"Damped peak");
    }
    check(harmonic_amplitude({3,0,0},{0,4,0})==4.&&harmonic_amplitude({3,0,0},{4,0,0})==5.,"Orbit");
    rejected([&]{load.at(-1.,.02);});
    rejected([&]{load.at(2*expected,.02);});
    rejected([&]{load.sweep(0.);});
    forces[1][0]=0.;forces[0][0]=10.;
    check(HarmonicLoad(basis,forces).sweep(.02).maximum.mm==0.,"Constrained force");
    rejected([&]{natural_modes(mesh,d,0.);});
    rejected([&]{natural_modes(mesh,d,std::numeric_limits<double>::quiet_NaN());});
    d.joints[0].fixed[0]=false;
    rejected([&]{natural_modes(mesh,d,rho);});
    d.joints[0].fixed[0]=true;
    d.joints[1].fixed[0]=true;
    rejected([&]{natural_modes(mesh,d,rho);});
    d.frame=true;
    d.joints[1].fixed={};
    d.joints[0].rotation.fixed_rotation={true,true,true};
    d.sections[0].bending={80000.,I,I,1500.,25.};
    const auto modes=natural_modes(mesh,d,rho,6,12);
    const double beta[]{1.875104068711961,4.694091132974175,7.854757438237612};
    check(modes.modes.size()==6,"Missing cantilever modes");
    for(int k=0;k<6;++k){
        const auto& m=modes.modes[k];
        const double f=std::pow(beta[k/2]/L,2)*std::sqrt(E*I/(rho*1.e-12*A))/(2*pi);
        std::cout<<"Cantilever "<<k+1<<": "<<m.frequency_Hz<<" Hz, analytical "<<f<<" Hz\n";
        check(std::abs(m.frequency_Hz/f-1.)<.0002&&m.translation[0]==Vector{}&&
              m.rotation[0]==Vector{}&&m.relative_residual<=1.e-7,"Cantilever frequency or support");
        if(k%2){
            const auto& a=modes.modes[k-1].translation[1];const auto& b=m.translation[1];
            check(std::abs(a[1]*b[1]+a[2]*b[2])<1.e-6*std::hypot(a[1],a[2])*std::hypot(b[1],b[2]),
                  "Repeated bending eigenspace lost");
        }
    }
    const auto saved=d;
    d.joints.back().force_N={123,456,789};d.sections[0].temperature={20.,1.e-5};
    d.joints[1].rotation.moment_Nmm={1000,0,0};
    const auto heavier=natural_modes(mesh,d,4*rho,6,12);
    for(int i=0;i<6;++i)check(std::abs(heavier.modes[i].frequency_Hz*2/modes.modes[i].frequency_Hz-1)<1.e-7,
        "Density law or static-load leakage");
    d=saved;
    d.joints[1].fixed={true,true,true};d.joints[1].rotation.hinged=true;
    const auto prop=natural_modes(mesh,d,rho,2,12);
    auto unlocked=d;
    unlocked.joints[0].rotation={};
    unlocked.joints[0].rotation.hinged=true;
    rejected([&]{natural_modes(mesh,unlocked,rho);}); // unrestrained axial spin
    const double propHz=std::pow(3.926602312047919/L,2)*std::sqrt(E*I/(rho*1.e-12*A))/(2*pi);
    check(std::abs(prop.modes[0].frequency_Hz/propHz-1)<.0001,"Released beam end");
    d=saved;
    d.joints[1].fixed={true,true,true};d.joints[1].rotation.fixed_rotation={false,true,true};
    const auto twist=natural_modes(mesh,d,rho,1,1);
    check(std::abs(twist.modes[0].frequency_Hz/
        (std::sqrt(3.*80000.*1500./(rho*1.e-12*2*I*L*L))/(2*pi))-1)<1.e-9,"Polar inertia in torsion");
}

void check_force_groups(){
    using namespace app::wire_results;
    Mesh mesh{{{0,0,0},{500,0,0},{1000,0,0}},{{{},0,1,0.,1.},{{},1,2,0.,1.}}};
    Definition data;
    data.joints.resize(3);data.sections.resize(2);
    for(auto& m:data.sections){m.area_mm2=20.;m.young_MPa=200000.;m.temperature={25.,12.e-6};}
    for(auto& j:data.joints)j.fixed={false,true,true};
    data.joints.front().fixed[0]=true;
    check(!ForceGroups::make(mesh,data,-1),"Empty force group");
    data.joints[1].force_N={3.,-4.,0.};
    data.joints[2].force_N={-12.,0.,5.};
    const auto all=ForceGroups::make(mesh,data,-1),split=ForceGroups::make(mesh,data,0);
    check(all&&split&&all->totals[0]==18.&&split->totals==std::array<double,2>{5.,13.}&&
          split->split_mm==750.&&!ForceGroups::make(mesh,data,2),"Force magnitudes and split");
    LoadResponses together(mesh,data,*all),independent(mesh,data,*split);
    for(double factor:{-3.,0.,1.,1.5}){
        const auto& u=together.evaluate(18.*factor,0.);
        const auto& v=independent.evaluate(5.*factor,13.*factor);
        const auto close=[](double x,double y){return std::abs(x-y)<1.e-10;};
        // Both 500 mm bars expand by 0.15 mm. The axial loads are -9 F and -12 F.
        for(auto* r:{&u,&v}){
            check(close(r->reaction_N[0][0],9.*factor)&&close(r->reaction_N[1][1],4.*factor)&&
                  close(r->reaction_N[2][2],-5.*factor)&&close(r->axial_N[0],-9.*factor)&&
                  close(r->axial_N[1],-12.*factor)&&close(r->displacement_mm[2][0],.3-21.*factor/8000.),
                  "Oblique force proportions, thermal offset or reversal");
        }
    }
}
void check_centerline(){
    using namespace app::wire_results;
    Mesh mesh{{{0,0,0},{1000,0,0}},{{{},0,1,0.,1.}}};
    FrameResult r;
    r.displacement_mm={{0,0,0},{4,2,0}};
    auto& m=mesh.members.front();
    check(Shape(mesh,m,r).displacement(.5)==Point{2,1,0},"Axial truss interpolation");
    r.rotation_rad={{0,0,0},{.01,0,.004}};
    for(bool reverse:{false,true}){
        if(reverse)std::swap(m.a,m.b);
        const Shape bend(mesh,m,r);
        for(double t:{0.,.25,.5,.75,1.}){
            const auto u=bend.displacement(reverse?1-t:t);
            check(std::abs(u.x-4*t)<1e-12&&std::abs(u.y-2*t*t)<1e-12&&u.z==0,
                  "Constant curvature with axial extension and twist");
        }
    }
    std::swap(m.a,m.b);
    r.displacement_mm[1]={};
    r.rotation_rad={{0,.004,0},{0,-.004,0}};
    check(Shape(mesh,m,r).displacement(.5)==Point{0,0,-1},"Y rotation must bend towards negative Z");
    check(fit_scale(mesh,r)==100,"Missing between-node deflection");
    r.rotation_rad.clear();
    check(fit_scale(mesh,r)==1,"Zero displacement magnification");
}
document::PartDocument bridge() {
    auto part=document::PartDocument::create_default();
    part.name="Warren 12 m";
    document::BodyHistoryGraph graph;
    auto body=graph.create_body("Warren");
    part.set_body_history(graph);
    for(int row=0;row<2;++row){
        auto sk=sketcher::Sketch::create_default();
        auto owner=document::PartDocument::create_sketch_container();
        sk.owner_container_id=owner.id;
        sk.name=row?"Diagonals":"Chords";
        for(int i=0;i<6;++i){
            const auto x=2000.*i;
            if(row){
                (void)sk.add_segment(x,0,x+1000,2000);
                (void)sk.add_segment(x+1000,2000,x+2000,0);
            }else{
                (void)sk.add_segment(x,0,x+2000,0);
                if(i<5)(void)sk.add_segment(x+1000,2000,x+3000,2000);
            }
        }
        workspace::insert_new_sketch(part,std::move(sk),std::move(owner));
    }
    part.resolve_constructions();
    check(part.body_owner_for_object(part.history.front().id)!=nullptr,"Missing bridge body");
    return part;
}
std::vector<Line> lines_of(const workspace::Workspace& live,const std::string& id) {
    auto candidates=occurrences(live,id);
    check(candidates.size()==1,"Expected one bridge");
    std::vector<Line> lines;
    for(const auto& sk:sketches(live,id,candidates.front()))lines.insert(lines.end(),sk.lines.begin(),sk.lines.end());
    return lines;
}
#include "arch_bridge_example.inc"
void solve_bridge(const Mesh& mesh,const Definition& d) {
    std::vector<Section> sections;
    std::vector<Condition> bc;
    for(const auto& m:d.sections)sections.push_back({m.young_MPa,m.area_mm2});
    for(const auto& j:d.joints)bc.push_back({j.fixed,j.force_N});
    const auto result=solve(mesh,sections,bc);
    unsigned supports=0;
    for(unsigned i=0;i<mesh.nodes.size();++i)if(bc[i].fixed[1]) {
        ++supports;
        check(std::abs(result.reaction_N[i][1]-25000)<1.e-6,"Incorrect support force");
    }
    check(supports==2,"Lost support");
    for(unsigned k=0;k<mesh.members.size();++k) {
        const auto a=mesh.nodes[mesh.members[k].a],b=mesh.nodes[mesh.members[k].b];
        if(a.x==0||b.x==0)check(std::abs(result.axial_N[k]-(a.y==b.y?12500.:-12500.*std::sqrt(5.)))<1.e-6,"End joint equilibrium");
    }
}
Definition setup(const std::vector<Line>& lines) {
    const auto mesh=split(lines);
    check(mesh.nodes.size()==13&&mesh.members.size()==23,"Incorrect Warren connectivity");
    auto d=bindings(lines,mesh,true);
    for(unsigned i=0;i<mesh.nodes.size();++i){
        auto& j=d.joints[i];
        const auto p=mesh.nodes[i];
        j.fixed={p.x==0,p.x==0||p.x==12000,true};
        if(p.y==0&&!j.fixed[1])j.force_N[1]=-10000;
        j.visible=p.y==0;
    }
    for(auto& m:d.sections)m.area_mm2=m.sketch?1800.:2400.;
    solve_bridge(mesh,d);return d;
}
void verify(const workspace::Workspace& live,const std::string& id){
    auto lines=lines_of(live,id);
    const auto d=prepare(live,id).initial.value();
    std::ranges::reverse(lines);
    const auto mesh=split(lines);
    solve_bridge(mesh,bindings(lines,mesh,true,&d));
    auto lost=lines;lost.front().source.segment="replaced";
    rejected([&]{(void)bindings(lost,split(lost),true,&d);});
    for(auto& line:lines){line.a.x+=300;line.b.x+=300;}
    check(bindings(lines,split(lines),true,&d).joints==bindings(lines,mesh,true,&d).joints,"Rigid translation lost inputs");
}
// The live controls, including Cancel and re-opening, are exercised by
// zima_cpp_wire_fem_ui_contract. Exercise the native storage independently.
Definition frame_example(Definition d,double moment){
    d.frame=true;
    d.joints.at(0).rotation.fixed_rotation={true,true,true};
    d.joints.at(2).rotation.moment_Nmm[2]=moment;
    for(auto& sec:d.sections){
        const double a2=sec.area_mm2*sec.area_mm2;
        sec.bending={sec.young_MPa/2.6,a2/12.,a2/12.,.140577*a2,0.};
    }
    return d;
}
void frame_storage(workspace::Workspace& live,const std::string& id,const fs::path& output,bool assembly){
    const auto edit=prepare(live,id);
    const auto old=*edit.initial;
    check(!old.frame,"Legacy mode changed");
    auto saved=frame_example(old,-150000);
    document::TrussProfile p;
    p.name="20x10";
    p.loops={{{0,0},{10,0},{10,20},{0,20}}};
    document::section_math::properties(p);
    saved.profiles.push_back(p);
    for(int i:{0,1}){
        auto& m=saved.sections.at(i);
        m.profile=1;m.profile_deg=i*30.;
        m.area_mm2=p.area_mm2;m.bending.iy_mm4=p.iy_mm4;m.bending.iz_mm4=p.iz_mm4;
        m.bending.roll_deg=m.profile_deg;
    }
    rejected([&]{auto bad=saved;bad.sections[0].profile=2;commit(live,edit,bad);});
    rejected([&]{auto bad=saved;bad.sections[0].profile_deg=45;commit(live,edit,bad);});
    saved.sections[0].bending.torsion_mm4=0;
    rejected([&]{commit(live,edit,saved);});
    check(prepare(live,id).initial==old,"Invalid torsion constant changed the document");
    saved.sections[0].bending.torsion_mm4=1400;
    saved.sections[0].temperature={-40,12e-6};
    saved.gravity={true,2700.,3.71,19.,-32.5};
    saved.sections[0].cable_initial_N=250.;
    saved.sections[1].cable_initial_N=0.;
    saved.joints[0].mass_kg=87.5;
    saved.sections[0].material=document::MemberMaterial{"S355JR",7850.,saved.sections[0].bending.shear_MPa,true};
    saved.sections[1].material=document::MemberMaterial{"Al",2700.,saved.sections[1].bending.shear_MPa,false,2};
    rejected([&]{auto bad=saved;bad.sections[1].material->axis=4;commit(live,edit,bad);});
    rejected([&]{auto bad=saved;bad.joints[0].mass_kg=-1.;commit(live,edit,bad);});
    rejected([&]{auto bad=saved;bad.sections[1].material->density_kg_m3=0.;commit(live,edit,bad);});
    saved.measurements={{false,0,0},{true,0,.25}};
    rejected([&]{auto bad=saved;bad.measurements[0].index=unsigned(saved.joints.size());commit(live,edit,bad);});
    rejected([&]{auto bad=saved;bad.measurements[1].fraction=1.1;commit(live,edit,bad);});
    rejected([&]{auto bad=saved;bad.sections[0].temperature.delta_K=INFINITY;commit(live,edit,bad);});
    check(commit(live,edit,saved),"Frame not committed");
    check(!commit(live,prepare(live,id),saved),"Unchanged frame made an edit");
    auto roundtrip=[&](auto& session){
        check(session.undo()&&session.document().sketch_trusses.at(1)==old&&
              session.redo()&&session.document().sketch_trusses.at(1)==saved,"Frame undo/redo");
        auto second=saved;
        second.joints.front().force_N[0]+=123.;
        second.joints.back().rotation.hinged=true;
        const auto add=prepare(live,id,0);
        check(!add.initial&&add.study_id==2&&commit(live,add,second),"Create second study");
        const auto pair=session.document().sketch_trusses;
        check(pair.size()==2&&pair.at(1)==saved&&pair.at(2)==second,"Study isolation");
        rejected([&]{commit(live,add,saved);});
        check(session.undo()&&session.document().sketch_trusses.size()==1&&session.redo()&&
              session.document().sketch_trusses==pair,"Study undo/redo");
        session.document().save(output);
        check(commit(live,prepare(live,id,1),std::nullopt)&&session.document().sketch_trusses.size()==1&&
              prepare(live,id,2).initial==second&&session.undo()&&session.document().sketch_trusses==pair,
              "Removal retargeted sibling");
    };
    if(assembly)roundtrip(live.open_assembly(id)->session);
    else roundtrip(live.open_part(id)->session);
    const auto after=assembly?zima::assembly::AssemblyDocument::load(output,{},false).sketch_trusses:
        document::PartDocument::load(output).sketch_trusses;
    check(after.size()==2&&after.at(1)==saved&&after.at(2)==prepare(live,id,2).initial,"Frame disk readback");
    auto lines=lines_of(live,id);
    std::ranges::reverse(lines);
    const auto mesh=split(lines);
    const auto rebound=bindings(lines,mesh,true,&saved);
    check(rebound.joints.at(rebound.measurements.at(0).index)==saved.joints.at(0)&&
          rebound.sections.at(rebound.measurements.at(1).index).temperature==saved.sections[0].temperature,
          "Measurement or thermal input rebound to wrong member");
    check(rebound.frame&&rebound.gravity==saved.gravity,"Lost frame or gravity on rebind");
    for(const auto& m:rebound.sections)for(const auto& source:saved.sections)
        if(m.segment==source.segment&&m.sketch==source.sketch)
            check(m.bending==source.bending&&m.profile==source.profile&&m.profile_deg==source.profile_deg&&
                  m.material==source.material&&m.cable_initial_N==source.cable_initial_N,"Section rebound to wrong member");
    (void)solve_frame(mesh,rebound);
}
void check_example() {
    const auto root=QFileInfo(__FILE__).absolutePath()+"/../../";
    const auto file=fs::path((root+"examples/fem/Warren-12m.prtz").toStdWString());
    auto part=document::PartDocument::load(file);
    workspace::Workspace live;
    live.add_part(part,{},file);
    verify(live,part.document_id);
    const auto d=frame_example(part.sketch_trusses.at(1),100000);
    check(commit(live,prepare(live,part.document_id),d),"Example transition");
    auto& session=live.open_part(part.document_id)->session;
    const auto lines=lines_of(live,part.document_id);
    const auto mesh=split(lines);
    const auto result=solve_frame(mesh,bindings(lines,mesh,true,&d));
    // Equilibrium about the global origin, including the five 10 kN loads.
    double ry=-50000.,mz=100000.-50000.*6000.;
    for(std::size_t i=0;i<mesh.nodes.size();++i){
        const auto p=mesh.nodes[i];
        const auto r=result.reaction_N[i];
        ry+=r[1];
        mz+=result.reaction_Nmm[i][2]+p.x*r[1]-p.y*r[0];
    }
    check(std::abs(ry)<1.e-5&&std::abs(mz)<0.01,"Unbalanced frame example");
    if(qEnvironmentVariableIsSet("ZIMA_FRAME_EXAMPLE")){
        const fs::path file_out(qEnvironmentVariable("ZIMA_FRAME_EXAMPLE").toStdWString());
        check(!fs::exists(file_out),"Frame example destination exists");
        session.document().save(file_out);
        check(document::PartDocument::load(file_out).sketch_trusses.at(1)==d,"Frame example readback");
    }
    check(session.undo()&&session.document().sketch_trusses.at(1)==part.sketch_trusses.at(1),"Bridge inputs changed");
}
void check_material_sources(){
    const auto folder=fs::path(QFileInfo(__FILE__).absolutePath().toStdWString())/"../../config/materials";
    // Seal compounds supply mass and hardness. Printed coupon data alone
    // cannot define an elastic member. Keep the positive check for other files.
    std::map<fs::path,double> mass_only{
        {"08_elastomers/EPDM-70.matz",1.30e-6},{"08_elastomers/FKM-75.matz",1.99e-6},
        {"08_elastomers/NBR-70.matz",1.23e-6},{"08_elastomers/TPU-93.matz",1.20e-6}};
    const auto compounds=mass_only.size();
    std::set<fs::path> filaments{"09_filament/PLA-FFF.matz","09_filament/PETG-FFF.matz","09_filament/ABS-FFF.matz",
        "09_filament/ASA-FFF.matz","09_filament/PC-FFF.matz","09_filament/CoPA-FFF.matz","09_filament/TPU-95A-FFF.matz"};
    int count=0;
    for(const auto& item:fs::recursive_directory_iterator(folder))if(item.path().extension()==".matz"){
        const auto data=document::load_material_library(item.path());
        const auto material=member_material(data,false);
        const auto compound=mass_only.find(item.path().lexically_relative(folder));
        if(compound!=mass_only.end()){
            const auto density=document::material_density_from_fields(data.properties,data.units);
            if(!density||std::abs(*density-compound->second)>1.e-15||data.properties.at("HARDNESS").empty())
                throw std::runtime_error("Invalid seal compound properties: "+item.path().string());
            if(material)throw std::runtime_error("Accepted seal compound without elastic data: "+item.path().string());
            mass_only.erase(compound);
        }else if(filaments.erase(item.path().lexically_relative(folder))){
            if(material)throw std::runtime_error("Accepted a printed specimen as a structural member: "+item.path().string());
        }else{
            if(!material)throw std::runtime_error("Incomplete default member material: "+item.path().string());
            ++count;
        }
    }
    check(mass_only.empty(),"Missing factory seal compound");
    check(filaments.empty(),"Missing factory filament");
    check(count>=64,"Missing factory material families");
    auto spruce=document::load_material_library(folder/"07_wood/solid_timber/Spruce-MC12.matz");
    auto p=bridge();
    p.physical_parameters=spruce.properties;
    p.physical_parameter_units=spruce.units;
    workspace::Workspace live;live.add_part(p);
    const auto choices=sketches(live,p.document_id,occurrences(live,p.document_id).at(0));
    const auto& axes=choices.at(0).materials;
    check(axes[0]&&axes[1]&&axes[2]&&axes[0]->material.from_part&&axes[0]->young_MPa==10700.&&
          axes[1]->young_MPa==710.&&axes[2]->young_MPa==430.&&axes[2]->material.shear_MPa==620.,
          "Part material axes not available for sketch");
    spruce.properties.erase("SHEAR_MODULUS_13");
    check(!member_material(spruce,false,3)&&member_material(spruce,false,1),"Incomplete direction accepted");
    spruce.properties["YOUNG_MODULUS_1"]="10.7";spruce.units["YOUNG_MODULUS_1"]="GPa";
    check(member_material(spruce,false)->young_MPa==10700.,"Directional unit conversion");
    std::cout<<count<<" default member materials and "<<compounds<<" mass-only seal compounds\n";
}
void run(const fs::path& dir,const fs::path& example) {
    auto p=bridge();
    const auto id=p.document_id;
    workspace::Workspace live;live.add_part(p);
    auto draft=prepare(live,id);
    const auto data=setup(lines_of(live,id));
    check(commit(live,draft,data),"Initial commit failed");
    rejected([&]{commit(live,draft,data);});
    auto& session=live.open_part(id)->session;
    check(session.undo()&&session.document().sketch_trusses.empty()&&session.redo()&&session.document().sketch_trusses.at(1)==data,"Part Undo/Redo");
    p=session.document();
    const auto file=dir/"Warren.prtz";
    p.save(file);
    auto loaded=document::PartDocument::load(file);
    check(loaded.sketch_trusses.at(1)==data,"Part inputs changed");
    workspace::Workspace opened;opened.add_part(loaded);verify(opened,id);
    auto j=p.serialized();
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"]["sections"][0]["area_mm2"]=0;(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"]["joints"][0]["anchors"][0]["source"]=999;(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["format_version"]=86;(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["sketch_truss"].push_back(j["sketch_truss"].at(0));(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["id"]=0;(void)document::PartDocument::from_serialized(bad);});
    const auto old_materials=[](auto& study){
        for(auto& joint:study["joints"])joint.erase("mass_kg");
        for(auto& section:study["sections"])section.erase("material");
    };
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"]["joints"][0]["mass_kg"]=true;
        (void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;old_materials(bad["sketch_truss"][0]["definition"]);(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["format_version"]=91;(void)document::PartDocument::from_serialized(bad);});
    auto legacy_fields=[&](auto& study){
        old_materials(study);
        study.erase("gravity");study.erase("measurements");
        for(auto& section:study["sections"]){section.erase("cable_initial_N");section.erase("delta_K");section.erase("expansion_per_K");}
    };
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"].erase("measurements");(void)document::PartDocument::from_serialized(bad);});
    for(auto key:{"density_kg_m3","acceleration_m_s2","azimuth_deg","elevation_deg"}){
        rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"]["gravity"][key]=false;
            (void)document::PartDocument::from_serialized(bad);});
    }
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"]["gravity"]["elevation_deg"]=91.;
        (void)document::PartDocument::from_serialized(bad);});
    auto old_members=[](auto& row){
        row["sketch_truss"][0]["definition"].erase("gravity");
        for(auto& section:row["sketch_truss"][0]["definition"]["sections"])section.erase("cable_initial_N");
    };
    rejected([&]{auto bad=j;old_members(bad);(void)document::PartDocument::from_serialized(bad);});
    rejected([&]{auto bad=j;bad["format_version"]=90;(void)document::PartDocument::from_serialized(bad);});
    j["format_version"]=91;old_materials(j["sketch_truss"][0]["definition"]);
    check(document::PartDocument::from_serialized(j).sketch_trusses.at(1)==data,"Part numeric material and mass defaults");
    j["format_version"]=90;old_members(j);
    check(document::PartDocument::from_serialized(j).sketch_trusses.at(1)==data,"Part cable defaults");
    j["format_version"]=89;legacy_fields(j["sketch_truss"][0]["definition"]);
    check(document::PartDocument::from_serialized(j).sketch_trusses.at(1)==data,"Part thermal defaults");
    j["sketch_truss"]=document::truss_json(data,false);legacy_fields(j["sketch_truss"]);j["format_version"]=88;
    check(document::PartDocument::from_serialized(j).sketch_trusses==p.sketch_trusses,"Single Part study conversion");
    j["sketch_truss"].erase("profiles");j["format_version"]=87;
    check(document::PartDocument::from_serialized(j).sketch_trusses.at(1)==data,"Legacy numeric sections");
    j["sketch_truss"].erase("frame");j["format_version"]=86;
    check(document::PartDocument::from_serialized(j).sketch_trusses.at(1)==data,"Legacy truss converted to frame");
    j.erase("sketch_truss");j["format_version"]=85;
    check(document::PartDocument::from_serialized(j).sketch_trusses.empty(),"Unexpected legacy inputs");
    auto a=assembly::AssemblyDocument::create_default();
    const auto aid=a.document_id;
    for(std::size_t i=0;i<2;++i)a.insert_sketch(p.sketches[i],p.history[i]);
    workspace::Workspace assembly;assembly.add_assembly(a);
    check(commit(assembly,prepare(assembly,aid),setup(lines_of(assembly,aid))),"Assembly commit failed");
    auto& as=assembly.open_assembly(aid)->session;
    check(as.undo()&&as.document().sketch_trusses.empty()&&as.redo(),"Assembly Undo/Redo");
    const auto asmfile=dir/"Warren.asmz";
    as.document().save(asmfile);
    workspace::Workspace reopened;reopened.add_assembly(assembly::AssemblyDocument::load(asmfile,{},false));
    verify(reopened,aid);
    auto legacy=as.document().serialized();
    rejected([&]{auto bad=legacy;old_members(bad);(void)assembly::AssemblyDocument::from_serialized(bad);});
    rejected([&]{auto bad=legacy;bad["format_version"]=72;(void)assembly::AssemblyDocument::from_serialized(bad);});
    legacy["format_version"]=73;old_materials(legacy["sketch_truss"][0]["definition"]);
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_trusses==as.document().sketch_trusses,"Assembly numeric material and mass defaults");
    legacy["format_version"]=72;old_members(legacy);
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_trusses==as.document().sketch_trusses,"Assembly cable defaults");
    legacy["format_version"]=71;legacy_fields(legacy["sketch_truss"][0]["definition"]);
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_trusses==as.document().sketch_trusses,"Assembly thermal defaults");
    legacy["sketch_truss"]=document::truss_json(as.document().sketch_trusses.at(1),true);legacy_fields(legacy["sketch_truss"]);legacy["format_version"]=70;
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_trusses==as.document().sketch_trusses,"Single Assembly study conversion");
    legacy["sketch_truss"].erase("profiles");legacy["format_version"]=69;
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_trusses.at(1)==as.document().sketch_trusses.at(1),"Legacy numeric sections");
    legacy["format_version"]=68;legacy["sketch_truss"].erase("frame");
    check(assembly::AssemblyDocument::from_serialized(legacy).sketch_trusses.at(1)==as.document().sketch_trusses.at(1),"Legacy Assembly truss");
    frame_storage(opened,id,dir/"Frame.prtz",false);
    frame_storage(reopened,aid,dir/"Frame.asmz",true);
    auto top=assembly::AssemblyDocument::create_default();
    top.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
        p.name,id,file,document::component_source(p,{})));
    const auto top_id=top.document_id;
    workspace::Workspace from_part;from_part.add_part(p,{},file);from_part.add_assembly(top);
    const auto selected=setup(lines_of(from_part,top_id));
    check(!selected.sketches[0].occurrence.empty()&&selected.sketches[0].document==id,"Lost Part occurrence");
    check(commit(from_part,prepare(from_part,top_id),selected),"Occurrence commit");
    const auto placed=dir/"Placed.asmz";
    from_part.open_assembly(top_id)->session.document().save(placed);
    workspace::Workspace linked;
    linked.add_part(loaded,{},file);
    linked.add_assembly(assembly::AssemblyDocument::load(placed,{},false));
    verify(linked,top_id);
    check(linked.open_part(id)->session.document().sketch_trusses.at(1)==data,"Assembly changed source Part");
    if(!example.empty()){
        check(!fs::exists(example),"Example destination exists");
        fs::copy_file(file,example);
    }
}
}
int main(int argc,char** argv){
    QApplication app(argc,argv);
    try {
        if(argc==2&&std::string_view(argv[1])=="--profile-only"){profile_properties();return 0;}
        if(argc==3&&std::string_view(argv[1])=="--write-gravity-bridge"){
            arch_bridge(fs::u8path(argv[2]),true,true);return 0;
        }
        if(argc==3&&(std::string_view(argv[1])=="--write-bridge"||std::string_view(argv[1])=="--test-bridge")){
            arch_bridge(fs::u8path(argv[2]),std::string_view(argv[1])=="--write-bridge");return 0;
        }
        QTemporaryDir tmp;check(tmp.isValid(),"Temporary directory");
        const auto count=kernel::body_calculation_count.load();
        run(fs::path(tmp.path().toStdWString()),argc==2?fs::u8path(argv[1]):fs::path{});
        check_centerline();
        check_force_groups();
        check_gravity();
        check_member_mass();
        check_material_sources();
        check_cables();
        check_natural_modes();
        profile_properties();
        check_example();
        check(count==kernel::body_calculation_count.load(),"Unexpected Body calculation");
        std::cout<<"Warren bridge, Part and Assembly, 13 joints, 23 members, reactions 25 kN, native and frame checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
