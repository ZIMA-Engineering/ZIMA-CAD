#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/face_milled_gear_domain.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepTools.hxx>
#include <TopExp_Explorer.hxx>
#include <Standard_Failure.hxx>
#include <chrono>
#include <iostream>
#include <set>
#include <iomanip>
using namespace zima::kernel;
namespace {
void check(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
std::set<std::string> identities(const ViewerMesh& mesh){
    std::set<std::string> result;
    for(const auto& r:mesh.triangle_references)result.insert(r.owner_id+":"+r.semantic_key);
    for(const auto& e:mesh.original_references.edges)result.insert(e.reference.owner_id+":"+e.reference.semantic_key);
    return result;
}
void verify(bool bevel,unsigned member,bool placed,bool zero_corner=false){
    Sweep3DRequest request;auto& law=request.face_milled_gear.emplace();law.member=member;
    if(bevel){auto& p=law.parameters;p.spiral_bevel=true;p.offset=0;p.module=2;p.pinion_teeth=20;p.wheel_teeth=40;
        p.cutter_radius=50;p.pinion_spiral_degrees=35;p.cutter_point_width=1.5;}
    if(zero_corner)law.parameters.cutter_corner_factor=0;
    if(placed){law.left_hand=true;law.negative_width=0;law.positive_width=5;law.origin={11,12,13};law.x_axis={0,0,1};law.normal={0,1,0};}
    std::vector<HistoryOperation> operations{{"gear",request}};OcctKernel engine;
    const auto start=std::chrono::steady_clock::now();
    std::cout<<"begin bevel="<<bevel<<" member="<<member<<" placed_left_one_sided="<<placed<<" zero_corner="<<zero_corner<<std::endl;
    auto cache=engine.evaluate_history(operations);check(cache.size()==1,"Missing face-milled gear calculation");
    for(const auto& error:cache.back().calculation_errors)std::cerr<<error.second<<std::endl;
    check(cache.back().calculation_errors.empty(),"Face-milled gear calculation failed");
    auto body=cache.back();engine.ensure_body_properties(body);check(body.volume>0,"Face-milled gear has no material");
    const auto shape=read_calculated_body_shape(body);check(BRepCheck_Analyzer(shape).IsValid(),"Invalid gear BRep");
    unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;check(solids==1,"Disconnected gear");
    const gearing::FaceMilledGearDomain d(law.parameters,member,law.negative_width,law.positive_width);
    const auto world=[&](std::array<double,3> q){
        q[2]-=d.axis_origin;if(law.left_hand)q[1]=-q[1];
        const auto& x=law.x_axis;const auto& z=law.normal;
        const std::array y{z.y*x.z-z.z*x.y,z.z*x.x-z.x*x.z,z.x*x.y-z.y*x.x};
        return gp_Pnt(law.origin.x+x.x*q[0]+y[0]*q[1]+z.x*q[2],law.origin.y+x.y*q[0]+y[1]*q[1]+z.y*q[2],law.origin.z+x.z*q[0]+y[2]*q[1]+z.z*q[2]);
    };
    double worst=0;unsigned witnesses=0;
    BRepClass3d_SolidClassifier classifier(shape);
    for(int side:{-1,1})for(double t:{.3,.45,.6})for(double fraction:{.2,.5,.8}){
        const double station=d.low+(d.high-d.low)*fraction;
        const double theta=d.theta_at(2,t,side,station);const auto q=d.point(2,t,theta,side);
        const double height=std::hypot(q[0],q[1])*std::cos(d.delta)-q[2]*std::sin(d.delta);
        if(height> d.envelope.pitch.addendum[member]-.05*law.parameters.module)continue;
        const auto sample=world(q);
        BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(sample).Vertex(),shape);
        check(distance.IsDone()&&distance.Value()<law.surface_tolerance+2e-6,"Native flank left its analytic generating surface");
        worst=std::max(worst,distance.Value());
        constexpr double h=1e-5;
        const gp_Vec du(world(d.point(2,t-h,theta,side)),world(d.point(2,t+h,theta,side)));
        const gp_Vec dv(world(d.point(2,t,theta-h,side)),world(d.point(2,t,theta+h,side)));
        const auto n=du.Crossed(dv).Normalized()*(.005*law.parameters.module);
        classifier.Perform(sample.Translated(n),1e-7);const auto plus=classifier.State();
        classifier.Perform(sample.Translated(-n),1e-7);const auto minus=classifier.State();
        check((plus==TopAbs_IN&&minus==TopAbs_OUT)||(plus==TopAbs_OUT&&minus==TopAbs_IN),"Generated flank has the wrong material side");++witnesses;
    }
    check(witnesses>=8,"Insufficient finite working-flank witnesses");
    const auto ids=identities(body.mesh);
    check(std::ranges::any_of(ids,[](const auto& id){return id.find("face-milled:tooth:0:left-flank")!=std::string::npos;})&&
        std::ranges::any_of(ids,[](const auto& id){return id.find("face-milled:tooth:0:right-flank")!=std::string::npos;}),"Generated flanks lost their authored identities");
    const auto before=history_operation_calculation_count.load();const auto reused=engine.evaluate_history_incremental(operations,cache);
    check(history_operation_calculation_count.load()==before&&identities(reused.back().mesh)==ids,"Unchanged gear recalculated or changed reference identities");
    if(!placed&&member==0){
        auto cold=engine.evaluate_history(operations).back();engine.ensure_body_properties(cold);
        check(std::abs(cold.volume-body.volume)<1e-9*body.volume&&cold.source_fingerprint==body.source_fingerprint&&identities(cold.mesh)==ids,
            "Cold regeneration changed material or stable references");
    }
    std::cout<<std::setprecision(17)<<"bevel="<<bevel<<" member="<<member<<" placed="<<placed<<" volume="<<body.volume
        <<" zero_corner="<<zero_corner
        <<" witnesses="<<witnesses<<" maximum_flank_error="<<worst<<" references="<<ids.size()
        <<" full_fixture_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
}
int main(int argc,char** argv){try{
    if(argc>1&&std::string(argv[1])=="--zero-corner"){
        for(bool bevel:{false,true})for(unsigned member=0;member<2;++member)verify(bevel,member,false,true);
        return 0;
    }
    const bool bevel=argc>1&&std::string(argv[1])=="--bevel";
    for(bool placed:{false,true})for(unsigned member=0;member<2;++member)verify(bevel,member,placed);
    return 0;
}catch(const Standard_Failure& e){std::cerr<<e.GetMessageString()<<std::endl;return 1;}
catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
