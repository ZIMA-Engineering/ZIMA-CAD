#include <zima/workspace/tolerance_analysis.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <nlohmann/json.hpp>
#include <source_location>
#include <iostream>

using namespace zima;
using namespace workspace::tolerance;
namespace fs=std::filesystem;
namespace {
void check(bool pass,std::source_location l=std::source_location::current()){
    if(!pass)throw std::runtime_error("Tolerance test line "+std::to_string(l.line()));
}
void close_to(double a,double b,std::source_location l=std::source_location::current()){
    check(std::abs(a-b)<1.e-9,l);
}
void reference(const Result& r){
    check(r.complete);close_to(r.nominal,.2);close_to(r.min,-.03);close_to(r.max,.43);
    close_to(r.mean,.2);close_to(r.sigma*3,std::sqrt(.0189));
    check(r.mean-3*r.sigma>.05&&r.mean+3*r.sigma<.35);
}
std::vector<ToleranceTerm> stack(){
    return {{"A","manual",{},{},{},1,50,-.1,.1},
            {"B","manual",{},{},{},-1,30,-.05,.05},
            {"C","manual",{},{},{},-1,19.8,-.08,.08}};
}
void numeric(){
    auto t=stack();auto r=evaluate(t);reference(r);
    close_to(r.influence[0],100.*.1/.23);close_to(r.variance[0],100.*.01/.0189);
    auto a=simulate(r,.05,.35,50000,16),b=simulate(r,.05,.35,50000,16);
    check(a.trials==50000&&a.bins==b.bins&&a.failed==b.failed&&a.failed>0&&a.failed<200);
    check(!simulate(r,{},{},50000,16,[]{return true;}).trials);
    t[0].lower=-.2;t[0].upper=0;t[1].lower=-.01;t[1].upper=.02;
    r=evaluate(t);close_to(r.min,-.10);close_to(r.max,.29);close_to(r.mean,.095);
    t[0].lower.reset();check(!evaluate(t).complete);
    t=stack();t.resize(1);t[0].source="dimension";t[0].owner="feature";t[0].key="thickness";t[0].path="1:a";
    t.push_back(t[0]);t[1].factor=-1;
    r=evaluate(t);check(r.complete);close_to(r.min,0);close_to(r.sigma,0);
    t[1].path="1:b";r=evaluate(t);close_to(r.max,.2);close_to(3*r.sigma,std::sqrt(.02));
    t[0].uniform=true;t[0].sigma=.1;t[0].mean=50.02;r=evaluate(t);close_to(r.mean,.02);check(!r.normal);
    check(simulate(r,{},{},1000,1).trials==1000);
}
void limits(){
    ManufacturingTolerance m{"m"};
    close_to(*general(m,"linear",30.),.2);close_to(*general(m,"linear",30.0001),.3);
    close_to(*general(m,"edge",6),.5);close_to(*general(m,"angle",10),1.);
    check(!general({},"linear",50)&&!general({"f"},"linear",2001)&&!general({"v"},"linear",3));
    close_to(*general({"test",{{"linear",1.,10.,.15}}},"linear",4.),.15);
    kernel::DimensionTextStyle d;d.tolerance_mode="symmetric";d.symmetric_tolerance="0,001";d.value_unit="in";
    close_to(deviations(d)->second,.0254);d.value_unit="mm";d.tolerance_mode="single_deviation";d.single_tolerance="-0.2";
    check(deviations(d)==Range{{-.2,0.}});
    d.tolerance_mode="deviations";d.lower_tolerance="0.05";d.upper_tolerance="+0.08";
    check(deviations(d)==Range{{-.05,.08}});
    d.lower_tolerance="+0.1";check(!deviations(d));
    d.tolerance_mode="basic";check(!deviations(d));
}
ToleranceStudy automatic(){
    Catalogue c;
    std::map<std::string,double> x;
    std::vector<Ref> a,b;
    for(auto& t:stack()){
        t.path="1:X1:"+t.name;t.owner="feature";t.key="parameter:side0_length";t.source="dimension";t.factor=1;
        a.push_back({kernel::MeasurementKind::Face,t.owner,"start:from:1:s",t.path});
        b.push_back({kernel::MeasurementKind::Face,t.owner,"end:from:1:s",t.path});
        x[t.path]=t.name=="C"?30.:0.;
        c.values.push_back({t});
    }
    const auto mate=[&](Ref first,Ref second){
        auto& m=c.contacts.emplace_back();m.supports={first,second};m.source="mate";m.owner="owner";
        m.key=first.instance_path;m.lower=m.upper=0.;
    };
    mate(a[1],a[0]);mate(a[2],b[1]);
    const auto resolve=[&](const Ref& ref)->std::optional<Geometry>{
        auto it=std::ranges::find(a,ref.instance_path,&Ref::instance_path);
        if(it==a.end())return {};
        auto s=std::make_shared<kernel::SurfaceGeometry>();
        s->origin.z=x.at(ref.instance_path)+(ref.semantic_key.starts_with("end:")?c.values[it-a.begin()].term.nominal:0.);
        s->axis.z=ref.semantic_key.starts_with("end:")?1.:-1.;
        Geometry g;g.reference=ref;g.source_faces.emplace_back().surface=s;return g;
    };
    auto target=distance(*resolve(b[2]),*resolve(b[0]));check(target.has_value());close_to(target->value,.2);
    const auto choices=chains(c,b[2],b[0],*target,resolve);check(choices.size()==1);
    reference(evaluate(choices.front()));
    x[a[2].instance_path]=31.;
    close_to(distance(*resolve(b[2]),*resolve(b[0]),target->axis)->value,-.8);
    check(chains(c,b[2],b[0],*target,resolve).empty());
    x[a[2].instance_path]=30.;
    auto saved=c.contacts.back();c.contacts.pop_back();check(chains(c,b[2],b[0],*target,resolve).empty());
    c.contacts.push_back(saved);check(chains(c,b[2],b[0],*target,resolve).size()==1);
    return {"a","Stack",false,{b[2],b[0]},target->axis,choices.front(),.05,.35};
}
void model(const fs::path& directory){
    kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();
    const auto id=part.document_id;part.name="Stack";
    document::BodyHistoryGraph graph;(void)graph.create_body("Stack");part.set_body_history(graph);
    part.manufacturing_tolerance.grade="m";
    workspace::Workspace w;const auto file=directory/"Stack.prtz";
    w.add_part(std::move(part),{},file);
    auto sketch=sketcher::Sketch::create_default();
    (void)sketch.add_circle(0,0,10.);
    auto feature=document::PartDocument::create_feature_container(sketch.id);feature.feature.sides[0].length=50.;
    workspace::commit_profile(w,engine,id,feature,workspace::ProfileEditMode::Create,sketch);
    auto& session=w.open_part(id)->session;
    const auto symbol=session.document().dimension_identifiers.identifier(feature.id,"parameter:side0_length");
    auto next=session.document();check(!symbol.empty());
    const auto cat=catalogue(w,id);
    auto it=std::ranges::find(cat.values,symbol,&Dimension::id);check(it!=cat.values.end());
    close_to(it->term.nominal,50.);check(it->term.upper.has_value());close_to(*it->term.upper,.3);
    auto& style=next.dimension_layouts.emplace_back(feature.id,"parameter:side0_length").layout.text_style.emplace();
    style.tolerance_mode="symmetric";style.symmetric_tolerance="0.10";style.value_unit="mm";
    auto dims=dimensions(next,workspace::relation_dimensions(next));
    auto explicit_size=std::ranges::find(dims,symbol,&Dimension::id);
    check(explicit_size!=dims.end()&&explicit_size->term.upper&&explicit_size->source=="individual");
    close_to(*explicit_size->term.upper,.1);
    next=session.document();
    next.relations="limit = "+symbol+".MAX";next.user_parameters["limit"]="0";
    auto inputs=workspace::relation_inputs(next,{});
    auto results=document::RelationProgram(next.relations).evaluate(inputs);
    close_to(std::get<double>(results.at("limit").data),50.3);
    bool rejected=false;
    try{(void)document::RelationProgram(symbol+" = "+symbol+".MAX").evaluate(inputs);}
    catch(const document::RelationError&){rejected=true;}
    check(rejected);
    const auto& mesh=session.calculated_boundaries().back().mesh;
    Ref first,last;
    for(const auto& f:mesh.original_references.triangle_references){
        if(f.semantic_key.find(":end:")==std::string::npos)continue;
        if(f.semantic_key.starts_with("start:from:"))first={kernel::MeasurementKind::Face,f.owner_id,f.semantic_key};
        if(f.semantic_key.starts_with("end:from:"))last={kernel::MeasurementKind::Face,f.owner_id,f.semantic_key};
    }
    const auto resolve=[&](const Ref& ref){return workspace::resolve_measurement(w,id,ref,mesh);};
    auto p=resolve(first),q=resolve(last);check(p&&q);
    auto gap=distance(*p,*q);check(gap.has_value());close_to(gap->value,50.);
    const auto found=chains(cat,first,last,*gap,resolve);
    check(found.size()==1&&found.front().size()==1);close_to(evaluate(found.front()).min,49.7);
    auto settings=workspace::file_settings(w,id);check(settings.manufacturing.has_value());
    const auto initial=session.revision();(void)workspace::set_file_settings(w,engine,id,settings);
    check(session.revision()==initial);
    settings.manufacturing->grade="f";(void)workspace::set_file_settings(w,engine,id,settings);
    check(session.document().manufacturing_tolerance.grade=="f"&&session.undo()&&session.document().manufacturing_tolerance.grade=="m");
    next=session.document();
    next.tolerance_studies.push_back({"stack","Analysis",false,{},{},stack(),.05,.35});
    session.commit(next,session.calculated_boundaries());check(session.undo()&&session.document().tolerance_studies.empty());
    check(session.redo()&&session.document().tolerance_studies==next.tolerance_studies);
    session.document().save(file,session.calculated_boundaries());
    auto loaded=document::PartDocument::load(file);
    check(loaded.tolerance_studies==next.tolerance_studies&&loaded.manufacturing_tolerance==next.manufacturing_tolerance);
    reference(evaluate(loaded.tolerance_studies[0].terms));
    auto sub=assembly::AssemblyDocument::create_default();sub.name="Sub";const auto sub_id=sub.document_id;
    w.add_assembly(std::move(sub),directory/"Sub.asmz");
    auto first_id=w.insert_open_part(sub_id,id,"Inner");
    auto parent=assembly::AssemblyDocument::create_default();parent.name="Parent";const auto parent_id=parent.document_id;
    w.add_assembly(std::move(parent),directory/"Parent.asmz");
    auto outer_id=w.insert_open_assembly(parent_id,sub_id,"Outer");
    auto other_id=w.insert_open_part(parent_id,id,"Other");
    const auto nested_path=assembly::InstancePath{}.child(outer_id).child(first_id).encoded();
    const auto direct_path=assembly::InstancePath{}.child(other_id).encoded();
    auto all=catalogue(w,parent_id,{nested_path,direct_path});
    std::vector<ToleranceTerm> terms;
    for(auto& d:all.values)if(d.id==symbol&&(d.term.path==nested_path||d.term.path==direct_path))terms.push_back(d.term);
    check(terms.size()==2);terms[1].factor=-1;close_to(evaluate(terms).max,.6);
    auto assembly=assembly::AssemblyDocument::create_default();
    assembly.name="Assembly";assembly.tolerance_studies={automatic()};
    const auto path=directory/"Assembly.asmz";assembly.save(path);
    auto reopened=assembly::AssemblyDocument::load(path);
    check(reopened.tolerance_studies==assembly.tolerance_studies);
    reference(evaluate(reopened.tolerance_studies.front().terms));
}
}
int main(){
    try{
        numeric();limits();automatic();
        auto directory=fs::temp_directory_path()/("zc-tolerance-"+kernel::make_stable_id());
        fs::create_directories(directory);model(directory);
        for(auto name:{"Stack.prtz","Assembly.asmz"})fs::remove(directory/name);
        fs::remove(directory);
        std::cout<<"Tolerance analysis PASS\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
