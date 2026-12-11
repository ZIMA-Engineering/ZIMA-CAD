#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/cnc_herringbone_geometry.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepTools.hxx>
#include <TopExp_Explorer.hxx>
#include <filesystem>
#include <chrono>
#include <iostream>
#include <set>
#include <iomanip>
using namespace zima::kernel;
namespace cnc=gearing::cnc_herringbone;
void check(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
std::set<std::string> identities(const ViewerMesh& mesh){
    std::set<std::string> result;
    for(const auto& r:mesh.triangle_references)result.insert(r.owner_id+":"+r.semantic_key);
    for(const auto& r:mesh.original_references.edges)result.insert(r.reference.owner_id+":"+r.reference.semantic_key);
    return result;
}
void verify(unsigned teeth,double width,bool placed,bool cold){
    Sweep3DRequest request;auto& law=request.cnc_herringbone.emplace();law.parameters.teeth=teeth;law.width=width;
    if(placed){law.parameters.helix_degrees=-25;law.origin={11,12,13};law.x_axis={0,0,1};law.normal={0,1,0};}
    std::vector<HistoryOperation> operations{{"gear",request}};OcctKernel engine;
    const auto start=std::chrono::steady_clock::now();std::cout<<"START teeth="<<teeth<<" width="<<width<<" placed="<<placed<<std::endl;
    auto cache=engine.evaluate_history(operations);check(cache.size()==1,"Missing CNC gear calculation");
    for(const auto& e:cache.back().calculation_errors)std::cerr<<e.second<<std::endl;
    check(cache.back().calculation_errors.empty(),"CNC gear calculation failed");
    const auto calculated=std::chrono::steady_clock::now();std::cout<<"CALCULATED seconds="<<std::chrono::duration<double>(calculated-start).count()<<std::endl;
    auto body=cache.back();engine.ensure_body_properties(body);check(body.volume>0,"CNC gear has no material");
    const auto shape=read_calculated_body_shape(body);check(BRepCheck_Analyzer(shape).IsValid(),"Invalid CNC gear BRep");
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;check(solids==1,"CNC gear is disconnected");
    const auto world=[&](cnc::Vector q){const auto& x=law.x_axis;const auto& z=law.normal;
        const std::array y{z.y*x.z-z.z*x.y,z.z*x.x-z.x*x.z,z.x*x.y-z.y*x.x};
        return gp_Pnt(law.origin.x+x.x*q[0]+y[0]*q[1]+z.x*q[2],law.origin.y+x.y*q[0]+y[1]*q[1]+z.y*q[2],law.origin.z+x.z*q[0]+y[2]*q[1]+z.z*q[2]);};
    const cnc::Envelope envelope(law.parameters);cnc::ThreePassFloor floor(envelope);double worst=0;unsigned witnesses=0;
    BRepClass3d_SolidClassifier classifier(shape);
    for(int side:{-1,1})for(double u:{.3,.5,.7})for(double z:{-width*.4,0.,width*.4}){
        const auto q=envelope.at(2,u,z,side,side).point;if(std::hypot(q[0],q[1])>=envelope.tool.profile.ra-.02)continue;
        const auto point=world(q);BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(point).Vertex(),shape);
        check(distance.IsDone()&&distance.Value()<law.surface_tolerance+2e-6,"CNC flank left its exact cutter envelope");worst=std::max(worst,distance.Value());
        const double r=std::hypot(q[0],q[1]),angle=std::atan2(-q[0],q[1]);
        for(int sign:{-1,1}){const double t=angle+sign*.003/r;classifier.Perform(world({-r*std::sin(t),r*std::cos(t),z}),1e-7);
            check(classifier.State()==(sign==side?TopAbs_IN:TopAbs_OUT),"CNC flank has the wrong material side");}++witnesses;
    }
    for(int lower:{-1,0})for(bool second:{false,true})for(double z:{-width*.1,0.,width*.1}){
        const auto q=floor.at(lower,second,.45,z);BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(world(q)).Vertex(),shape);
        check(distance.IsDone()&&distance.Value()<law.surface_tolerance+2e-6,"CNC floor lost the physical pass ridge");worst=std::max(worst,distance.Value());++witnesses;
    }
    const auto ids=identities(body.mesh);
    for(const auto* role:{"left:flank","right:flank","floor:-1:previous","floor:0:next"})
        check(std::ranges::any_of(ids,[&](const auto& id){return id.find(role)!=std::string::npos;}),"CNC gear lost authored reference roles");
    const auto count=history_operation_calculation_count.load();const auto reused=engine.evaluate_history_incremental(operations,cache);
    check(history_operation_calculation_count.load()==count&&identities(reused.back().mesh)==ids,"Unchanged CNC gear recalculated or changed identities");
    if(cold){auto again=engine.evaluate_history(operations).back();engine.ensure_body_properties(again);
        check(again.calculation_errors.empty()&&std::abs(again.volume-body.volume)<1e-9*body.volume&&again.source_fingerprint==body.source_fingerprint&&
            identities(again.mesh)==ids,"Cold CNC gear changed geometry or identities");}
    const auto output=std::filesystem::path("build/verification/cnc-herringbone-native-1211");std::filesystem::create_directories(output);
    BRepTools::Write(shape,(output/("gear-"+std::to_string(teeth)+"-"+std::to_string(int(width))+(placed?"-placed":"")+".brep")).string().c_str());
    std::cout<<std::setprecision(17)<<"PASS teeth="<<teeth<<" width="<<width<<" placed="<<placed<<" volume="<<body.volume
        <<" witnesses="<<witnesses<<" error="<<worst<<" identities="<<ids.size()
        <<" elapsed="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
int main(int argc,char** argv){try{
    if(argc>1&&std::string(argv[1])=="--short"){verify(20,10,true,false);return 0;}
    if(argc>1&&std::string(argv[1])=="--wheel"){verify(40,20,true,false);return 0;}
    verify(20,20,false,true);
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
