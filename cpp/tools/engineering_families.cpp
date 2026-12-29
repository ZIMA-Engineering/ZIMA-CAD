#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/routing_ports.hpp>
#include <zima/workspace/component_set.hpp>
#include <zima/document/material_library.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/workspace/operation_input.hpp>
#include <BRepAdaptor_Curve.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <BRepTools.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopoDS.hxx>
#include <BRep_Builder.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <iostream>
#include <fstream>
#include <cmath>
#include <nlohmann/json.hpp>
#include <sstream>
#include <set>
#include <algorithm>

using namespace zima;
namespace fs=std::filesystem;
using Part=document::PartDocument;
namespace {
const kernel::OcctKernel engine;
void require(bool ok, const std::string& msg) { if(!ok)throw std::runtime_error(msg); }
void calculate(workspace::Workspace& live, const std::string& id) {
    workspace::PartCalculationPolicy policy;
    policy.reject_errors=true;
    policy.refresh_physical_properties=true;
    static_cast<void>(workspace::regenerate_part(live,engine,id,policy));
}
double check_mass(const Part& part, const std::vector<kernel::BodyResult>& bodies) {
    require(!bodies.empty()&&bodies.back().calculation_errors.empty(),"Invalid geometry");
    auto body=bodies.back();
    engine.ensure_body_properties(body);
    const double rho=std::stod(part.physical_parameters.at("MASS_DENSITY"));
    const double mass=std::stod(part.user_parameters.at("mass"));
    require(rho>0&&mass>0&&std::abs(body.volume*rho-mass)<0.50001*std::pow(10.,-std::stoi(part.document_precision.at("decimal_places"))),"Invalid physical mass "+std::to_string(body.volume*rho)+" vs "+std::to_string(mass));
    return body.volume;
}
void stock(const fs::path& path,const fs::path& out) {
    std::vector<kernel::BodyResult> bodies;
    auto part=Part::load(path,&bodies);
    const auto id=part.document_id;
    const auto grade=part.user_parameters.at("material");
    require(!bodies.empty(),"Missing reference");
    engine.ensure_body_properties(bodies.back());
    const auto vol=bodies.back().volume;
    require(!grade.empty()&&!part.physical_parameters.contains("MATERIAL_NAME")&&
        part.relations.find("material =")==std::string::npos,"Expected manually specified grade");
    const auto stock=part.user_parameters.at("stock");
    part.physical_parameters["MATERIAL_NAME"]=grade;
    part.relations="material = material.name\n"+part.relations;
    workspace::Workspace live;
    live.add_part(std::move(part),{});
    calculate(live,id);
    auto& session=live.open_part(id)->session;
    const auto& doc=session.document();
    require(std::abs(check_mass(doc,session.calculated_boundaries())-vol)<1e-6*vol&&
        doc.user_parameters.at("stock")==stock&&doc.user_parameters.at("material")==grade,"Stock changed");
    fs::create_directories(out.parent_path());
    doc.save(out,session.calculated_boundaries());
    bodies.clear();
    auto copy=Part::load(out,&bodies);
    require(copy.document_id==id&&copy.relations==doc.relations&&copy.history==doc.history&&
        copy.user_parameters.at("material")==grade,"Stock round-trip");
    check_mass(copy,bodies);
    document::MaterialData m{copy.physical_parameters,copy.physical_parameter_units,copy.material_parameter_descriptions};
    m.properties["MATERIAL_NAME"]="S355";
    require(workspace::set_material_data(live,id,m)&&session.document().user_parameters.at("material")=="S355",
        "Material did not follow replacement");
}
struct Member {
    std::string name;
    std::map<std::string,workspace::FamilyReference> refs;
    std::vector<std::string> threads;
    double volume{};
};
std::vector<std::string> thread_names(const Part& p) {
    std::vector<std::string> result;
    for(const auto& item:p.history) {
        if(item.feature_kind==document::FeatureKind::Thread&&item.thread.enabled)
            result.push_back(item.thread.designation);
        if(item.feature_kind==document::FeatureKind::ShaftThread)
            result.push_back(item.shaft_thread.designation);
    }
    return result;
}
Member measure(const std::string& path) {
    std::vector<kernel::BodyResult> bodies;
    auto part=Part::load(path,&bodies);
    auto id=part.document_id;
    Member member;
    member.name=fs::path(path).stem().string();
    auto at=member.name.find("-M");
    if(at!=std::string::npos)member.name.erase(0,at+1);
    require(!bodies.empty(),"Missing reference shape");
    engine.ensure_body_properties(bodies.back());
    member.volume=bodies.back().volume;
    member.threads=thread_names(part);
    workspace::Workspace live;
    live.add_part(std::move(part));
    for(auto& col:workspace::family_references(live,id))
        if(col.binding.kind=="dimension")member.refs.emplace(col.name,col);
    return member;
}
void generate(const std::string& line,const fs::path& target) {
    std::istringstream input(line);
    std::string name,source;
    std::getline(input,name,'|');
    std::vector<Member> members;
    Part generic;
    while(std::getline(input,source,'|')) {
        if(members.empty())generic=Part::load(source);
        members.push_back(measure(source));
    }
    require(!members.empty(),"Empty Family");
    // On these three recess types the drive geometry itself changes between
    // sizes. Extend only the plain shank of the M8 reference. Keep the recess,
    // head and threaded end unchanged and check the analytic volume increment
    // in both the generated and freshly reopened family.
    const auto stem=fs::path(name).stem().string();
    if(stem=="SHCS-ISO4762-generated"||stem=="LHCS-DIN7984-generated"||stem=="HLCS-ISO14579-generated") {
        const auto& base=members.front().refs;
        require(base.at("d9").binding.semantic_key=="parameter:side0_length"&&
            std::abs(std::stod(base.at("d9").value)-35.)<1.e-9&&
            std::abs(std::stod(base.at("d62").value)-8.)<1.e-9,"Expected M8 x 35 shank");
        for(int mm:{40,45,50}) {
            auto longer=members.front();
            longer.name="M08.0x0"+std::to_string(mm);
            longer.refs.at("d9").value=std::to_string(mm);
            longer.volume+=std::acos(-1.)*16.*(mm-35.);
            members.push_back(std::move(longer));
        }
    }
    const auto out=target/name;
    generic.name=out.stem().string();
    generic=Part::from_serialized(generic.serialized({},{kernel::make_stable_id(),{},out}));
    const auto& id=generic.document_id;
    std::set<std::string> driven;
    std::istringstream program(generic.relations);
    for(std::string line;std::getline(program,line);) {
        std::istringstream parse(line);
        std::string field;parse>>field;driven.insert(field);
    }
    document::FamilyTable table;
    for(auto& [key,ref]:members.front().refs) {
        const auto semantic=ref.binding.semantic_key;
        if(driven.contains(key)||semantic=="parameter:direction"||semantic=="parameter:root_diameter")continue;
        auto* feature=generic.find_container(ref.binding.owner_id);
        if(semantic=="parameter:bore_diameter"&&feature&&feature->thread.enabled)continue;
        const auto varies=std::ranges::any_of(members,[&](const auto& m){
            return m.refs.contains(key)&&m.refs.at(key).value!=ref.value;
        });
        if(!varies&&semantic!="parameter:pitch"&&!(table.columns.empty()&&std::stod(ref.value)>0))continue;
        table.columns.push_back(key);
        table.bindings[key]=ref.binding;
    }
    require(!table.columns.empty(),"No Family dimensions");
    std::vector<Member> accepted;
    for(auto& member:members) {
        document::FamilyInstance row;
        row.name=member.name;
        try {
            for(const auto& key:table.columns)row.values[key]=member.refs.at(key).value;
            workspace::Workspace probe;
            probe.add_part(generic);
            auto single=table;
            single.instances={row};
            static_cast<void>(workspace::set_family_table(probe,id,single));
            const auto code=workspace::open_family_instance(probe,engine,id,row.name,false);
            const auto& session=probe.open_part(code)->session;
            const auto vol=check_mass(session.document(),session.calculated_boundaries());
            require(std::abs(vol-member.volume)<std::max(1e-6,1.e-7*member.volume),"Geometry differs");
            require(thread_names(session.document())==member.threads,"Thread differs");
            table.instances.push_back(row);
            accepted.push_back(member);
        } catch(const std::exception& e){std::cerr<<name<<" "<<row.name<<" "<<e.what()<<'\n';}
    }
    require(!table.instances.empty(),"No validated Family rows");
    workspace::Workspace live;
    live.add_part(generic);
    static_cast<void>(workspace::set_family_table(live,id,table));
    calculate(live,id);
    auto& session=live.open_part(id)->session;
    check_mass(session.document(),session.calculated_boundaries());
    fs::create_directories(out.parent_path());
    session.document().save(out,session.calculated_boundaries());
    workspace::Workspace cold;
    cold.add_part(Part::load(out));
    for(auto& member:accepted) {
        const auto code=workspace::open_family_instance(cold,engine,id,member.name,false);
        const auto& result=cold.open_part(code)->session;
        const auto vol=check_mass(result.document(),result.calculated_boundaries());
        require(std::abs(vol-member.volume)<std::max(1e-6,1.e-7*member.volume)&&
            thread_names(result.document())==member.threads,"Family changed after reopen");
    }
    std::cout<<name<<" "<<accepted.size()<<"/"<<members.size()<<std::endl;
}
void inspect(const fs::path& path) {
    workspace::Workspace live;
    auto part=Part::load(path);
    auto id=part.document_id;
    live.add_part(std::move(part));
    for(auto& r:workspace::family_references(live,id))
        if(r.binding.kind=="dimension")
            std::cout<<r.name<<" "<<r.owner_name<<" "<<r.binding.semantic_key<<" "<<r.value<<"\n";
}
#include "engineering_pin_families.inc"
#include "engineering_retainers.inc"
#include "engineering_retainer_catalogue.inc"
#include "engineering_bearings.inc"
#include "engineering_sections.inc"
#include "engineering_heating.inc"
#include "engineering_fastener_sets.inc"
}
int main(int argc,char** argv) try {
    if(argc==3&&(std::string_view(argv[1])=="set-washers"||std::string_view(argv[1])=="verify-set-washers")){
        fastener_sets::washers(argv[2],std::string_view(argv[1])=="verify-set-washers");
        return 0;
    }
    if(argc==4&&(std::string_view(argv[1])=="fastener-sets"||std::string_view(argv[1])=="verify-fastener-sets")){
        fastener_sets::run(argv[2],argv[3],std::string_view(argv[1])=="verify-fastener-sets");
        return 0;
    }
    if((argc==4||argc==5)&&(std::string_view(argv[1])=="heating"||std::string_view(argv[1])=="verify-heating")) {
        heating::run(argv[2],argv[3],std::string_view(argv[1])=="verify-heating",argc==5?argv[4]:"");
        return 0;
    }
    if((argc==3||argc==4)&&(std::string_view(argv[1])=="sections"||std::string_view(argv[1])=="verify-sections")) {
        sections::catalogue(argv[2],std::string_view(argv[1])=="verify-sections",argc>3?argv[3]:"");
        return 0;
    }
    if((argc==3||argc==4)&&(std::string_view(argv[1])=="bearings"||std::string_view(argv[1])=="verify-bearings")) {
        bearings::catalogue(argv[2],std::string_view(argv[1])=="verify-bearings",argc>3?argv[3]:"");
        return 0;
    }
    if((argc==4||argc==5)&&(std::string_view(argv[1])=="retainers"||std::string_view(argv[1])=="verify-retainers")) {
        retainers::catalogue(argv[2],argv[3],argc==5?argv[4]:"",std::string_view(argv[1])=="verify-retainers");
        return 0;
    }
    if(argc==3&&std::string_view(argv[1])=="retainer-bounds") { retainers::bounds(argv[2]); return 0; }
    if(argc==3&&std::string_view(argv[1])=="linch") { retainers::linch_series(argv[2]); return 0; }
    if((argc==3||argc==4)&&(std::string_view(argv[1])=="split"||std::string_view(argv[1])=="verify-split")) {
        retainers::split_series(argv[2],argc==4?argv[3]:"",std::string_view(argv[1])=="verify-split");
        return 0;
    }
    if((argc==4||argc==5)&&(std::string_view(argv[1])=="pins"||std::string_view(argv[1])=="verify-pins"))
        return pin_families::run(argv[2],argv[3],argc==5?argv[4]:"",std::string_view(argv[1])=="verify-pins");
    if(argc==3&&std::string(argv[1])=="inspect"){inspect(argv[2]);return 0;}
    if(argc!=4)return 2;
    std::ifstream in(argv[2]);
    require(in.good(),"Input manifest missing");
    int count=0,errors=0;
    for(std::string path;std::getline(in,path);) try {
        if(path.empty())continue;
        if(std::string(argv[1])=="stock")stock(path,fs::path(argv[3])/path);
        else if(std::string(argv[1])=="generate")generate(path,argv[3]);
        else return 2;
        ++count;
    } catch(const std::exception& e){++errors;std::cerr<<path.substr(0,path.find('|'))<<" "<<e.what()<<std::endl;}
    std::cout<<count<<" passed, "<<errors<<" failed\n";
    return errors?1:0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
