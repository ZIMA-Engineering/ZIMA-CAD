#include "profile_solid_fixture.hpp"
#include "../app/fem_assembly_calculation.hpp"
#include "../app/fem_probe.hpp"
#include <zima/document/component_source.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <set>
#include <iostream>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance){if(std::abs(a-b)>tolerance){std::cerr<<a<<" != "<<b<<'\n';throw std::runtime_error("Assembly FEM analytical equation failed");}}
struct Part {
    document::PartDocument doc=document::PartDocument::create_default();std::vector<kernel::BodyResult> boundaries;std::string body;
    Part(std::string modulus,std::string unit,kernel::Vec3 size={2,2,2}) {
        auto feature=test::rectangular_feature(doc,size);doc.history={feature};document::BodyHistoryGraph graph;
        body=graph.create_body("Solid");graph.insert({document::PartHistoryKind::Feature,feature.id});doc.set_body_history(graph);
        doc.physical_parameters={{"YOUNG_MODULUS",modulus},{"POISSON_RATIO","0"}};doc.physical_parameter_units={{"YOUNG_MODULUS",unit}};
        kernel::OcctKernel kernel;boundaries=kernel.evaluate_history(doc.kernel_operations());
    }
};
document::FemRegionReference cap(const kernel::ViewerMesh& mesh,double z) {
    for(std::size_t t=0;t<mesh.triangle_references.size();++t) {
        bool match=true;for(unsigned i=0;i<3;++i)match&=std::abs(mesh.vertices[mesh.triangles[t*3+i]].z-z)<1e-8;
        if(match){const auto& face=mesh.triangle_references[t];return {face.owner_id,face.semantic_key,face.instance_path};}
    }
    throw std::runtime_error("Missing placed cap");
}
void equations(const app::FemAssemblyVolumeMesh& mesh,const app::FemStaticResult& result) {
    for(std::size_t i=0;i<mesh.mesh.surface.vertices.size();++i) {
        const auto p=mesh.mesh.surface.vertices[i];const auto u=result.displacement[i];
        near(u.x,0,2e-7);near(u.y,0,2e-7);near(u.z,.01*std::min(p.z+1.,2.)+.005*std::max(p.z-1.,0.),2e-7);
    }
    for(auto stress:result.element_von_mises_MPa)near(stress,10,2e-4);
    double reaction=0;for(const auto force:result.reaction)reaction+=force.z;
    near(reaction,-40,1e-5);
}
void run(document::FemElementOrder order) {
    Part first("  +1 ","GPa"),second("2000","MPa");workspace::Workspace live;
    live.add_part(first.doc,first.boundaries);live.add_part(second.doc,second.boundaries);
    auto doc=assembly::AssemblyDocument::create_default();
    auto a=assembly::AssemblyDocument::create_part_occurrence("First",first.doc.document_id,{},document::component_source(first.doc,first.boundaries));
    auto b=assembly::AssemblyDocument::create_part_occurrence("Second",second.doc.document_id,{},document::component_source(second.doc,second.boundaries));b.placement.z=2;
    doc.components={a,b};live.add_assembly(doc);
    assembly::FemSourceSelection left{assembly::InstancePath{{a.occurrence_id}}.encoded(),first.doc.document_id,first.body};
    assembly::FemSourceSelection right{assembly::InstancePath{{b.occurrence_id}}.encoded(),second.doc.document_id,second.body};
    auto whole=left;whole.body_id.clear();assembly::FemStudy study;study.name="Two materials";study.sources={whole,right};
    study.mesh.order=order;study.mesh.maximum_size_mm=.9;
    auto sources=workspace::read_assembly_fem_sources(live,doc.document_id,study);
    document::FemCondition fixed;fixed.id="fixed";fixed.name="Fixed end";fixed.region=document::FemRegionKind::Surface;fixed.references={cap(sources.bodies[0].placed->mesh,-1)};
    document::FemCondition force;force.id="load";force.name="Traction";force.kind=document::FemConditionKind::Pressure;
    force.region=document::FemRegionKind::Surface;force.references={cap(sources.bodies[1].placed->mesh,3)};force.pressure_MPa=10;force.pressure_reversed=true;
    study.conditions={{fixed,{left}},{force,{right}}};study.connections={{"bond","Interface",left,right}};
    const auto count=kernel::body_calculation_count.load();
    const auto definition=assembly::fem_calculation_definition(study);
    const auto domains=app::fem_assembly_mesh_definition(study,sources);
    const auto mesh=app::generate_fem_assembly_volume_mesh(sources.aggregate,definition,domains);
    const auto materials=app::fem_assembly_element_materials(sources,mesh.element_bodies);
    for(std::size_t i=0;i<materials.size();++i)near(materials[i].young_MPa,mesh.element_bodies[i]?2000:1000,1e-12);
    const auto solved=app::solve_fem_linear_statics_materials(mesh.mesh,definition,materials);equations(mesh,solved);
    check(kernel::body_calculation_count.load()==count,"Assembly analysis regenerated CAD");
    auto disconnected=study;disconnected.connections.clear();
    const auto free_mesh=app::generate_fem_assembly_volume_mesh(sources.aggregate,definition,app::fem_assembly_mesh_definition(disconnected,sources));
    bool rigid=false;try{static_cast<void>(app::solve_fem_linear_statics_materials(free_mesh.mesh,definition,app::fem_assembly_element_materials(sources,free_mesh.element_bodies)));}
    catch(const std::runtime_error& error){rigid=std::string_view(error.what())=="The FEM constraints leave rigid-body motion.";}
    check(rigid,"Coincidence transferred load without an authored bond");
    const std::array<std::size_t,1> first_body{0},second_body{1};
    const auto first_probe=app::locate_fem_point_in_bodies(free_mesh.mesh,{0,0,1},free_mesh.element_bodies,first_body);
    const auto second_probe=app::locate_fem_point_in_bodies(free_mesh.mesh,{0,0,1},free_mesh.element_bodies,second_body);
    check(first_probe&&second_probe&&free_mesh.element_bodies[first_probe->element]==0&&free_mesh.element_bodies[second_probe->element]==1,
        "A coincident interface measurement crossed its authored target Body");
    std::vector<kernel::Vec3> field(free_mesh.mesh.surface.vertices.size());
    for(std::size_t e=0;e<free_mesh.mesh.tetrahedra.size();++e)for(unsigned n=0;n<(order==document::FemElementOrder::Quadratic?10u:4u);++n)
        field[free_mesh.mesh.tetrahedra[e][n]]={double(free_mesh.element_bodies[e]+1),0,0};
    near(app::fem_probe_displacement(free_mesh.mesh,*first_probe,field).x,1,1e-10);
    near(app::fem_probe_displacement(free_mesh.mesh,*second_probe,field).x,2,1e-10);
}
void weld_case(document::FemElementOrder order,bool fillet,bool spot=false,bool touching=false,bool limited=false) {
    const bool direct=spot||touching;
    Part plate("1000","MPa",{8,fillet?5.:2.,1}),rib("2000","MPa",{8,fillet?1.:2.,fillet?2.:1.});
    workspace::Workspace live;
    live.add_part(plate.doc,plate.boundaries);live.add_part(rib.doc,rib.boundaries);
    auto doc=assembly::AssemblyDocument::create_default();
    auto a=assembly::AssemblyDocument::create_part_occurrence("Plate",plate.doc.document_id,{},document::component_source(plate.doc,plate.boundaries));
    auto b=assembly::AssemblyDocument::create_part_occurrence("Rib",rib.doc.document_id,{},document::component_source(rib.doc,rib.boundaries));
    a.placement.z=-.5;b.placement.z=direct?.5:fillet?1.:1.5;
    const auto face=[](const auto& part,bool side,double location) {
        const auto& mesh=part.calculated_source->mesh;
        for(std::size_t t=0;t<mesh.triangle_references.size();++t) {
            bool match=true;
            for(unsigned i=0;i<3;++i) {
                const auto p=mesh.vertices[mesh.triangles[t*3+i]];
                match&=std::abs((side?p.y:p.z)-location)<1e-8;
            }
            if(match) {
                const auto& ref=mesh.triangle_references[t];
                return assembly::WeldFace{part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
            }
        }
        throw std::runtime_error("Missing weld face");
    };
    doc.components={a,b};doc.synchronize_history();
    assembly::Weld weld;weld.id="deposit";
    auto& d=weld.definition;d.material="Fixture";d.density_kg_m3=7850;
    d.faces={face(a,false,.5),face(b,fillet,fillet?.5:-.5)};
    d.kind=fillet?assembly::WeldDefinition::Kind::Fillet:assembly::WeldDefinition::Kind::Butt;
    d.to_rim=touching;d.full=!fillet;d.offset=1;d.length=2;d.count=2;d.pitch=4;d.size=fillet?.5:2;
    d.reverse=order==document::FemElementOrder::Quadratic;d.opposite=d.reverse;
    if(fillet&&d.reverse)d.crown=.08;
    if(spot) {
        d.kind=assembly::WeldDefinition::Kind::Spot;d.material.clear();d.density_kg_m3=0;
        d.full=false;d.size=.9;d.spot_x=.25;d.spot_angle=10.;
        if(d.reverse)std::swap(d.faces[0],d.faces[1]);
    }
    if(limited) {
        auto stop=assembly::AssemblyDocument::create_part_occurrence("Locator",plate.doc.document_id,{},a.calculated_source);
        stop.placement.z=10;stop.placement.rotation_z=75;stop.grounded=true;
        doc.components.push_back(stop);doc.synchronize_history();
        d.full=true;d.count=1;
        const bool forward=workspace::weld_guide(doc,d).tangent.x>0;
        d.end_faces[forward?0:1]=face(stop,true,2.5);
        d.end_faces[forward?1:0]=face(stop,true,-2.5);
    }
    workspace::calculate_weld(doc,weld);
    doc.welds.push_back(weld);doc.synchronize_history();live.add_assembly(doc);
    assembly::FemSourceSelection first{assembly::InstancePath{{a.occurrence_id}}.encoded(),plate.doc.document_id,plate.body};
    assembly::FemSourceSelection second{assembly::InstancePath{{b.occurrence_id}}.encoded(),rib.doc.document_id,rib.body};
    assembly::FemStudy study;study.name="Explicit weld";study.sources={first,second};study.mesh.order=order;
    study.mesh.maximum_size_mm=.85;study.mesh.minimum_size_mm=.08;
    const auto read=[&]{return workspace::read_assembly_fem_sources(live,doc.document_id,study);};
    check(read().welds.empty(),"Unselected weld connected the Parts");
    study.welds={{weld.id,d.material,spot?0.:500.,0,spot}};
    const auto rejected=[&] {
        try{static_cast<void>(read());}catch(const std::invalid_argument&){return;}
        throw std::runtime_error("Invalid weld study accepted");
    };
    study.sources.pop_back();rejected();study.sources.push_back(second);
    study.connections={{"b","Full bond",second,first}};rejected();study.connections.clear();
    study.welds.front().material="Other";rejected();study.welds.front().material=d.material;
    const auto sources=read();
    check(sources.welds.size()==1&&sources.aggregate.kernel_compound_bodies.size()==(direct?2:3),"Missing weld volume");
    document::FemCondition fixed;fixed.id="base";fixed.name="Support";fixed.region=document::FemRegionKind::Surface;
    fixed.references={cap(sources.bodies[0].placed->mesh,-1)};
    document::FemCondition load;load.id="force";load.name="Pull";load.kind=document::FemConditionKind::Pressure;
    load.region=document::FemRegionKind::Surface;load.references={cap(sources.bodies[1].placed->mesh,direct?1.:2.)};
    load.pressure_MPa=1;load.pressure_reversed=true;
    study.conditions={{fixed,{first}},{load,{second}}};
    const auto definition=assembly::fem_calculation_definition(study);
    const auto domains=app::fem_assembly_mesh_definition(study,sources);
    check(domains.bonded_bodies.empty()&&domains.weld_interfaces.size()==(direct||limited?0:fillet?4:2)&&domains.spot_interfaces.size()==(spot||limited?2:touching?1:0),"Incorrect contact strips");
    const auto mesh=app::generate_fem_assembly_volume_mesh(sources.aggregate,definition,domains);
    const auto materials=app::fem_assembly_element_materials(sources,mesh.element_bodies);
    check(!mesh.mesh.weld_faces.empty(),"Missing internal weld faces");
    double painted_area=0;
    for(const auto& facet:mesh.mesh.weld_faces) {
        const auto [a,b]=facet.cells;
        check(mesh.element_bodies[a]!=mesh.element_bodies[b],"Contact within one material");
        for(auto node:facet.nodes)for(auto cell:facet.cells) {
            const auto& t=mesh.mesh.tetrahedra[cell];
            check(std::find(t.begin(),t.begin()+(d.reverse?10:4),node)!=t.begin()+(d.reverse?10:4),"Wrong interface node");
        }
        const auto p=mesh.mesh.surface.vertices.at(facet.nodes[0]);
        const auto q=mesh.mesh.surface.vertices.at(facet.nodes[1]);
        const auto r=mesh.mesh.surface.vertices.at(facet.nodes[2]);
        painted_area+=.5*std::hypot((q.y-p.y)*(r.z-p.z)-(q.z-p.z)*(r.y-p.y),
            (q.z-p.z)*(r.x-p.x)-(q.x-p.x)*(r.z-p.z),(q.x-p.x)*(r.y-p.y)-(q.y-p.y)*(r.x-p.x));
    }
    if(limited)near(painted_area,2*std::sqrt(.5)*5/std::cos(std::acos(-1.)/12),1e-6);
    if(touching)near(painted_area,16.,1e-6);
    if(spot)near(painted_area,2*std::acos(-1.)*.45*.45,.09);
    std::array<std::set<unsigned>,3> nodes;
    for(std::size_t i=0;i<materials.size();++i) {
        const auto body=mesh.element_bodies[i];
        near(materials[i].young_MPa,body==2?500.:body?2000.:1000.,1e-10);
        for(unsigned j=0;j<(d.reverse?10:4);++j)nodes.at(body).insert(mesh.mesh.tetrahedra[i][j]);
    }
    check(direct==nodes[2].empty(),"Unexpected weld material domain");
    std::array<unsigned,2> shared{};
    for(auto node:nodes[0])if(nodes[1].contains(node)) {
        const auto p=mesh.mesh.surface.vertices[node];
        if(touching) {
            near(p.z,0.,1e-7);
            ++shared[0];continue;
        }
        if(spot) {
            const unsigned k=p.x<0?0:1;
            const double x=.25+(k?2.:-2.)*std::cos(10.*std::acos(-1.)/180.);
            const double y=(d.reverse?-1.:1.)*(k?2.:-2.)*std::sin(10.*std::acos(-1.)/180.);
            check(std::hypot(p.x-x,p.y-y)<=.45+1e-7&&std::abs(p.z)<1e-7,"Bond outside circular contact");
            ++shared[k];continue;
        }
        const auto angle=std::acos(-1.)/12.;
        const bool inside=limited?std::abs(p.x*std::cos(angle)-p.y*std::sin(angle))<=2.5+1e-7:
            std::abs(p.x)>=1-1e-7&&std::abs(p.x)<=3+1e-7;
        check(fillet&&nodes[2].contains(node)&&inside&&
            std::abs(p.y-.5)<1e-7&&std::abs(p.z)<1e-7,"Unwelded gap transmitted load");
    }
    if(touching)check(shared[0]>4&&weld.mass_kg()==0.,"Missing zero-gap interface or fictitious mass");
    if(spot)std::cout<<"Spot interface nodes "<<shared[0]<<" and "<<shared[1]<<"\n";
    if(spot)check(shared[0]>=32&&shared[1]>=32,"Incomplete spot row");
    const auto result=app::solve_fem_linear_statics_materials(mesh.mesh,definition,materials);
    double reaction=0;for(auto force:result.reaction)reaction+=force.z;
    near(reaction,fillet?-8.:-16.,1e-5);
    if(!fillet&&!spot) {
        for(auto node:nodes[1])if(mesh.mesh.surface.vertices[node].z>(touching?.999999:1.999999))
            near(result.displacement[node].z,.001+(touching?0.:.002)+.0005,1e-7);
        for(auto stress:result.element_von_mises_MPa)near(stress,1,1e-4);
    }
    check(workspace::assembly_fem_sources_current(live,doc.document_id,study,sources),"Fresh weld cache lost");
    auto& session=live.open_assembly(doc.document_id)->session;
    auto muted=session.document();muted.welds.front().suppressed=true;session.commit(muted);
    check(!workspace::assembly_fem_sources_current(live,doc.document_id,study,sources),"Suppressed weld retained cached mesh");
    rejected();check(session.undo()&&workspace::assembly_fem_sources_current(live,doc.document_id,study,sources),"Undo lost weld linkage");
    auto changed=session.document();
    if(spot)changed.welds.front().invalidate();
    else changed.welds.front().definition.material="Other";
    session.commit(changed);
    check(!workspace::assembly_fem_sources_current(live,doc.document_id,study,sources),"Changed filler retained stale solution");
    rejected();
    std::cout<<(spot?"Spots":limited?"Oblique fillet":fillet?"Intermittent fillet":"Butt")<<(d.reverse?" T10":" T4")<<" reaction "<<reaction<<" N\n";
}
void material_units() {
    document::MaterialData data;data.properties={{"POISSON_RATIO",".3"},{"YOUNG_MODULUS","1"}};
    for(const auto& [unit,expected]:std::map<std::string,double>{{"Pa",1e-6},{"kPa",1e-3},{"MPa",1},{"GPa",1000},{"psi",.006894757293168}}) {
        data.units["YOUNG_MODULUS"]=unit;near(app::fem_elastic_material(data).young_MPa,expected,1e-12);
    }
    data.units["YOUNG_MODULUS"]="invalid";check(std::isnan(app::fem_elastic_material(data).young_MPa),"Unknown material unit silently accepted");
    data.properties["POISSON_RATIO"]="0,3";check(std::isnan(app::fem_elastic_material(data).poisson),"Invalid persisted number silently accepted");
}
}
#include "fem_weld_examples.hpp"
int main(int argc,char** argv){try{
    if(argc==5&&std::string_view(argv[1])=="--weld-example"){
        demonstrations::generate(std::filesystem::absolute(argv[2]),argv[3],argv[4]);return 0;
    }
    if(argc==3&&std::string_view(argv[1])=="--check-weld-examples"){
        using namespace demonstrations;
        const double inset=std::sqrt(.5);
        const auto solve=[&](const std::string& name,V expected){
            const auto file=std::filesystem::absolute(argv[2])/name/(name+".asmz");
            Demo::solve(file,AssemblyDocument::load(file),expected);
        };
        solve("Spot-lap",{-100,0,0});solve("Hollow-tee",{99,0,0});
        solve("Mitred-frame",{0,0,.05*48*(100-inset)});
        solve("HEA-table",{0,0,.01*260*(500-inset)});
        return 0;
    }
    demonstrations::groove_equilibrium(false);
    demonstrations::groove_equilibrium(true);
    material_units();for(auto order:{document::FemElementOrder::Linear,document::FemElementOrder::Quadratic}){
    run(order);weld_case(order,false);weld_case(order,true);weld_case(order,true,false,false,true);weld_case(order,false,true);weld_case(order,false,false,true);
}std::cout<<"Assembly FEM pipeline: real occurrence/Body sources, Part materials, exact supports, explicit bond and analytical T4/T10 equilibrium passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
