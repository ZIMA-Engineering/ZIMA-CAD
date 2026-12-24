#include "profile_solid_fixture.hpp"
#include "body_measurement_fixture.hpp"
#include <zima/workspace/inserted_stock.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/weldment_source.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <TopExp_Explorer.hxx>
#include <iostream>
#ifdef ZIMA_ENABLE_FEM_MESHER
#include "../app/fem_assembly_calculation.hpp"
#endif

using namespace zima;
namespace {
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void near(double x,double y){require(std::abs(x-y)<1.e-7,"Unexpected volume");}
document::PartDocument make_part() {
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;
    auto body=graph.create_body("Target");graph.activate(body);part.set_body_history(graph);
    part.physical_parameters["MASS_DENSITY"]="2700";part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
    return part;
}
}
int main(int argc,char** argv)try{
    require(argc==2,"Examples directory required");
    kernel::OcctKernel engine;
    const auto weight=[&](const auto& doc,auto output) {
        engine.ensure_body_properties(output);
        const auto m=document::part_result_mass_kg(doc,output);
        require(m.has_value(),"Missing mass");
        return *m;
    };
    auto part=make_part();
    const auto directory=std::filesystem::temp_directory_path()/("zc-stock-"+part.document_id);
    std::filesystem::create_directory(directory);
    const auto file=directory/"source.prtz";
    part.physical_parameters["MASS_DENSITY"]="7850";
    auto block=test::rectangular_feature(part,{10,10,10});
    part.history.push_back(block);part.insert_history_entry(document::PartHistoryKind::Feature,block.id);
    auto boundaries=workspace::calculate_part_with_resolved_references(engine,part);
    part.save(file,boundaries);
    int failed=0;
    for(const std::string name:{"source","Spot-lap","Mitred-frame","Hollow-tee","HEA-table"})try{
        std::cerr<<name<<": choosing\n";
        const bool assembly=name!="source";
        workspace::Workspace live;
        if(!assembly)live.add_part(part,boundaries,file);
        const auto src=assembly?std::filesystem::path(argv[1])/name/(name+".asmz"):file;
        auto target=make_part();const auto id=target.document_id,body=target.body_history.active_body_id();
        const auto path=directory/("inserted-"+name+".prtz");live.add_part(target,{},path);
        const auto choices=workspace::stock_choices(live,src);
        require(choices.choices.size()==1,"Expected one connected group");
        require(!choices.choices.front().preview.empty(),"Missing stock wire preview");
        std::cerr<<name<<": inserting\n";
        const auto feature=workspace::insert_stock(live,engine,id,choices,choices.choices.front().id);
        auto& session=live.open_part(id)->session;
        const auto volume=[&]{return test::measured_volume(engine,session.calculated_boundaries().back());};
        const auto initial=volume();
        require(initial>0&&session.document().body_history.order().size()==1&&
            session.document().body_owner_for_object(feature)->scope.id==body,"Wrong target");
        auto stock=session.document().find_container(feature)->imported_step.weldment;
        require(stock&&stock->assembly==assembly,"Missing source");
        int solids=0;
        const auto shape=kernel::read_calculated_body_shape(session.calculated_boundaries().back());
        for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
        std::cerr<<name<<" solids="<<solids<<" regions="<<stock->regions.size()<<" joints="<<stock->joints.size()<<" volume="<<initial<<"\n";
        if(name=="Spot-lap"){
            unsigned n=0;for(const auto& j:stock->joints)n+=j.spots.size();
            require(solids==2&&n==4,"Spot sheet interface lost");
        }else require(solids==1,"Weld did not unite the stock");
        session.undo();require(session.document().history.empty(),"Insert undo");
        session.redo();near(volume(),initial);
        session.document().save(path,session.calculated_boundaries());
        std::vector<kernel::BodyResult> restored;
        auto opened=document::PartDocument::load(path,&restored);
        require(opened.find_container(feature)->imported_step==session.document().find_container(feature)->imported_step,"Reopen changed source");
        near(test::measured_volume(engine,restored.back()),initial);
#ifdef ZIMA_ENABLE_FEM_MESHER
        if(name=="Spot-lap"||name=="Mitred-frame") {
            document::FemDefinition def;def.source_id=body;
            def.mesh.order=document::FemElementOrder::Linear;
            def.mesh.maximum_size_mm=name=="Spot-lap"?4.:12.;
            const auto& input=restored.back().body_outputs.at(body).get();
            const bool lap=name=="Spot-lap";
            const auto cap=[&](bool loaded)->document::FemRegionReference {
                const auto& mesh=input.mesh;
                for(std::size_t t=0;t<mesh.triangle_references.size();++t) {
                    bool match=true,centre=false;
                    for(unsigned i=0;i<3;++i) {
                        const auto p=mesh.vertices[mesh.triangles[t*3+i]];
                        const auto d=loaded?1.:-1.;
                        centre|=std::abs(p.x)<90.;
                        match&=lap?std::abs(p.x-d*100.)<1.e-7:
                            (std::abs(p.z-d*12.)<1.e-7&&std::abs(p.y-d*65.)<13.);
                    }
                    if(match&&(lap||centre)) {
                        const auto& ref=mesh.triangle_references[t];
                        if(ref.owner_id.empty()||ref.semantic_key.empty())continue;
                        return {ref.owner_id,ref.semantic_key,ref.instance_path};
                    }
                }
                throw std::runtime_error("Missing inserted end face");
            };
            document::FemCondition fixed,force;
            fixed.id="fixed";fixed.name="Fixed";fixed.region=document::FemRegionKind::Surface;
            fixed.references={cap(false)};
            force.id="load";force.name="Load";force.kind=document::FemConditionKind::Pressure;
            force.region=document::FemRegionKind::Surface;force.references={cap(true)};
            force.pressure_MPa=lap?2.5:.05;force.pressure_reversed=lap;
            def.conditions={fixed,force};
            const auto domains=app::stock_fem_input(opened,input,def);
            require(domains.materials.size()==stock->regions.size(),"Material domains");
            const auto mesh=app::generate_fem_assembly_volume_mesh(input,def,domains.mesh);
            require(!mesh.element_bodies.empty(),"Empty stock mesh");
            const std::set<std::size_t> owners(mesh.element_bodies.begin(),mesh.element_bodies.end());
            require(owners.size()==domains.materials.size(),"Missing stock material");
            if(lap)require(!mesh.mesh.weld_faces.empty(),"Missing spot interfaces");
            std::vector<app::FemElasticMaterial> materials;
            for(const auto& region:domains.materials)materials.push_back(app::fem_elastic_material(region));
            std::vector<app::FemElasticMaterial> elements;
            for(auto index:mesh.element_bodies)elements.push_back(materials.at(index));
            const auto result=app::solve_fem_linear_statics_materials(mesh.mesh,def,elements);
            double reaction=0.;
            for(const auto& f:result.reaction)reaction+=lap?f.x:f.z;
            std::cerr<<name<<" reaction="<<reaction<<" N\n";
            require(std::abs(reaction-(lap?-100.:.05*48.*(100.-std::sqrt(.5))))<1.e-4,"Load transfer");
        }
#endif
        if(!assembly) {
            near(initial,1000);
            const auto back=workspace::stock_choices(live,path);
            require(back.choices.front().id==body,"Wrong source id");
            for(const auto& owner:{id,part.document_id}) {
                std::cerr<<"Testing dependency "<<(owner==id?"self":"indirect")<<"\n";
                const auto before=live.open_part(owner)->session.data_generation();
                bool rejected=false;
                try {workspace::insert_stock(live,engine,owner,back,body);}
                catch(const workspace::DocumentDependencyError& e) {rejected=std::string_view(e.code)=="dependency_cycle";}
                require(rejected&&live.open_part(owner)->session.data_generation()==before,"Dependency cycle");
            }
            std::cerr<<"Testing missing source\n";
            workspace::Workspace isolated;
            isolated.add_part(opened,restored,path);
            const auto backup=directory/"temporarily-missing.prtz";
            std::filesystem::rename(file,backup);
            bool missing=false;
            try {static_cast<void>(workspace::regenerate_part(isolated,engine,id));}
            catch(const std::exception&){missing=true;}
            std::filesystem::rename(backup,file);
            require(missing,"Missing source accepted");
            near(test::measured_volume(engine,isolated.open_part(id)->session.calculated_boundaries().back()),initial);
            std::cerr<<"Testing restored source\n";
            static_cast<void>(workspace::regenerate_part(isolated,engine,id));
            std::cerr<<"Testing machining\n";
            near(weight(opened,restored.back()),.00785);
            auto changed=part;changed.find_container(block.id)->extrusion.length_forward=10;
            auto next=workspace::calculate_part_with_resolved_references(engine,changed);
            live.open_part(part.document_id)->session.commit(std::move(changed),std::move(next));
            live.activate(part.document_id);live.activate(id);near(volume(),1000);
            static_cast<void>(workspace::regenerate_part(live,engine,id));near(volume(),2000);
            auto cut=test::rectangular_feature(opened,{2,2,20});cut.combine_mode=document::CombineMode::Subtract;
            opened.history.push_back(cut);opened.insert_history_entry(document::PartHistoryKind::Feature,cut.id);
            auto result=workspace::calculate_part_with_resolved_references(engine,opened,&restored);
            near(test::measured_volume(engine,result.back()),960);
            near(weight(opened,result.back()),960.*7850.e-9);
            auto add=test::rectangular_feature(opened,{4,4,12});
            opened.history.push_back(add);opened.insert_history_entry(document::PartHistoryKind::Feature,add.id);
            auto refill=workspace::calculate_part_with_resolved_references(engine,opened,&result);
            near(test::measured_volume(engine,refill.back()),1032);
            near(weight(opened,refill.back()),960.*7850.e-9+72.*2700.e-9);
            opened.save(path,refill);
            const auto closed=document::PartDocument::load(path,&restored);
            near(weight(closed,restored.back()),960.*7850.e-9+72.*2700.e-9);
        } else {
            static_cast<void>(workspace::regenerate_part(live,engine,id));
            near(volume(),initial);
        }
    }catch(const std::exception& e){++failed;std::cerr<<name<<" failed: "<<e.what()<<"\n";}
    if(!failed)std::filesystem::remove_all(directory);
    return failed?1:0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
