#include "wire_fem_results.hpp"
#include "wire_load_cycle.hpp"
#include <zima/workspace/truss_modes.hpp>
#include <zima/document/member_profile.hpp>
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
    auto part=document::PartDocument::load(root/"config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/11-I-SECTIONS/02-IPE/IPE-EN10365-120-L1000.prtz");
    const auto ipe=document::read_member_profile(part,"IPE 120");
    std::cerr<<"IPE 120 "<<ipe.area_mm2<<" "<<ipe.iy_mm4<<" "<<ipe.iz_mm4<<"\n";
    check(ipe.loops.size()==1&&std::abs(ipe.area_mm2-1321)<2&&
          std::abs(std::max(ipe.iy_mm4,ipe.iz_mm4)-3178000)<8000&&
          std::abs(std::min(ipe.iy_mm4,ipe.iz_mm4)-276700)<1500,"IPE 120 section");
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
    check(rebound.frame,"Lost frame on rebind");
    for(const auto& m:rebound.sections)for(const auto& source:saved.sections)
        if(m.segment==source.segment&&m.sketch==source.sketch)
            check(m.bending==source.bending&&m.profile==source.profile&&m.profile_deg==source.profile_deg,"Section rebound to wrong member");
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
    auto legacy_fields=[](auto& study){
        study.erase("measurements");
        for(auto& section:study["sections"]){section.erase("delta_K");section.erase("expansion_per_K");}
    };
    rejected([&]{auto bad=j;bad["sketch_truss"][0]["definition"].erase("measurements");(void)document::PartDocument::from_serialized(bad);});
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
        if(argc==3&&(std::string_view(argv[1])=="--write-bridge"||std::string_view(argv[1])=="--test-bridge")){
            arch_bridge(fs::u8path(argv[2]),std::string_view(argv[1])=="--write-bridge");return 0;
        }
        QTemporaryDir tmp;check(tmp.isValid(),"Temporary directory");
        const auto count=kernel::body_calculation_count.load();
        run(fs::path(tmp.path().toStdWString()),argc==2?fs::u8path(argv[1]):fs::path{});
        check_centerline();
        check_force_groups();
        check_natural_modes();
        profile_properties();
        check_example();
        check(count==kernel::body_calculation_count.load(),"Unexpected Body calculation");
        std::cout<<"Warren bridge, Part and Assembly, 13 joints, 23 members, reactions 25 kN, native and frame checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
