#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Check.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <TopExp_Explorer.hxx>
#include <filesystem>
#include <numbers>
#include <iostream>
#include <iomanip>
#include <chrono>
#include <stdexcept>
#include <array>
constexpr double pi=std::numbers::pi;
void check(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
std::array<TopoDS_Shape,2> load_pair(){
    const auto folder=std::filesystem::path("build/verification/cnc-herringbone-native-1211");
    std::array<TopoDS_Shape,2> gear;BRep_Builder builder;
    for(unsigned i=0;i<2;++i)check(BRepTools::Read(gear[i],(folder/(i?"gear-40-20-placed.brep":"gear-20-20.brep")).string().c_str(),builder),"Cannot load verified kernel pair");
    gp_Trsf local;local.SetDisplacement(gp_Ax3{},gp_Ax3(gp_Pnt(11,12,13),gp_Dir(0,1,0),gp_Dir(0,0,1)));local.Invert();
    gear[1]=BRepBuilderAPI_Transform(gear[1],local,true).Shape();
    return gear;
}
TopoDS_Shape common(const TopoDS_Shape& first,const TopoDS_Shape& second){
    NCollection_List<TopoDS_Shape> a,b;a.Append(first);b.Append(second);
    BRepAlgoAPI_Common operation;operation.SetArguments(a);operation.SetTools(b);operation.SetNonDestructive(true);
    operation.SetRunParallel(true);operation.SetFuzzyValue(1e-7);operation.Build();
    check(operation.IsDone()&&!operation.HasErrors()&&BRepCheck_Analyzer(operation.Shape()).IsValid(),"CNC verification intersection failed");
    return operation.Shape();
}
void check_pair(){
    const auto gear=load_pair();const double center=60/std::cos(25*pi/180);
    for(unsigned phase=0;phase<=17;++phase){
        const bool wrong=phase==17;const double turn=2*pi*double(phase)/(16*20);
        const std::array angles{-pi/2+turn,pi/2-pi/40-turn*.5+(wrong?.05:0)};
        std::array<TopoDS_Shape,2> placed;
        for(unsigned i=0;i<2;++i){gp_Trsf t;t.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),angles[i]);
            t.SetTranslationPart(gp_Vec(i?center:0,0,0));placed[i]=BRepBuilderAPI_Transform(gear[i],t,true).Shape();}
        const auto start=std::chrono::steady_clock::now();std::cout<<"START CNC PAIR phase="<<phase<<" wrong="<<wrong<<std::endl;
        const auto overlap=common(placed[0],placed[1]);GProp_GProps volume;
        const double accuracy=BRepGProp::VolumeProperties(overlap,volume,1e-10);
        std::cout<<std::setprecision(17)<<"CNC PAIR phase="<<phase<<" wrong="<<wrong<<" volume="<<volume.Mass()<<" integration_error="<<accuracy
            <<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<std::endl;
        check(wrong?volume.Mass()>.1:std::abs(volume.Mass())<.003,"CNC pair interference contract failed");
    }
    std::cout<<"PASS CNC BRep pair, 17 phases and wrong-phase negative control"<<std::endl;
}
void check_adjacent(){
    const auto gears=load_pair();
    for(unsigned member=0;member<2;++member){
        const unsigned teeth=member?40:20;const double turn=2*pi/teeth,start=pi/2-turn/2;
        const auto begin=std::chrono::steady_clock::now();
        const gp_Ax2 axis(gp_Pnt(0,0,-11),gp_Dir(0,0,1),gp_Dir(std::cos(start),std::sin(start),0));
        const auto wedge=BRepPrimAPI_MakeCylinder(axis,teeth/std::cos(25*pi/180)+3,22,2*turn).Shape();
        const auto adjacent=common(gears[member],wedge);unsigned faces=0;
        for(TopExp_Explorer it(adjacent,TopAbs_FACE);it.More();it.Next())++faces;
        std::cout<<"START CNC ADJACENT teeth="<<teeth<<" faces="<<faces<<std::endl;
        // The generator repeats one exact bounded angular sector. Two sectors
        // cover its entire interior and the identical periodic sewing interface.
        // This is a local periodic check, not a full-gear BRepAlgoAPI_Check run.
        BRepAlgoAPI_Check si;si.SetData(adjacent,false,true);si.SetRunParallel(true);si.Perform();
        check(si.IsValid(),"Adjacent CNC sectors have self-interference");
        GProp_GProps pair,whole;BRepGProp::VolumeProperties(adjacent,pair,1e-10);BRepGProp::VolumeProperties(gears[member],whole,1e-10);
        const double relative=std::abs(pair.Mass()*teeth/2-whole.Mass())/whole.Mass();
        check(relative<1e-7,"Periodic sector volume does not reproduce the whole gear");
        std::cout<<"PASS CNC adjacent sectors teeth="<<teeth<<" relative_volume="<<relative<<" seconds="
            <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<std::endl;
    }
}
int main(int argc,char** argv){try{
    if(argc>1&&std::string(argv[1])=="--adjacent")check_adjacent();else check_pair();
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
