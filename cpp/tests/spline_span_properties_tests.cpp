#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Vinert.hxx>
#include <BRepGProp_VinertGK.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Precision.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax1.hxx>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <future>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <unordered_set>
#include <vector>
#include "../modules/kernel_occt/src/spline_span_properties.inc"

void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
std::string serialized(const TopoDS_Shape& shape){std::ostringstream stream;BRepTools::Write(shape,stream);return stream.str();}
void compare(const TopoDS_Shape& shape,const char* label){
    const auto original=serialized(shape);GProp_GProps serial,parallel;double a{},b{};
    const auto start=std::chrono::steady_clock::now();
    check(spline_span_volume_properties(shape,serial,a,false),"Fixture did not exercise span integration");
    const auto middle=std::chrono::steady_clock::now();
    check(spline_span_volume_properties(shape,parallel,b,true),"Parallel span integration was unavailable");
    const auto finish=std::chrono::steady_clock::now();
    check(a==b&&serial.Mass()==parallel.Mass(),"Parallel integration changed volume or tensor mass");
    const auto x=serial.CentreOfMass(),y=parallel.CentreOfMass();
    check(x.X()==y.X()&&x.Y()==y.Y()&&x.Z()==y.Z(),"Parallel integration changed the centroid");
    const auto s=serial.MatrixOfInertia(),p=parallel.MatrixOfInertia();
    for(int row=1;row<=3;++row)for(int col=1;col<=3;++col)
        check(s.Value(row,col)==p.Value(row,col),"Parallel integration changed the inertia tensor");
    check(serialized(shape)==original,"Physical analysis changed source geometry or topology");
    std::cout<<std::setprecision(17)<<"PASS span integrals "<<label<<" volume="<<a
        <<" serial_s="<<std::chrono::duration<double>(middle-start).count()
        <<" parallel_s="<<std::chrono::duration<double>(finish-middle).count()
        <<" exact volume/centroid/inertia equality; unchanged source"<<std::endl;
}
int main(){try{
    const auto folder=std::filesystem::path("build/verification/cnc-herringbone-native-1211");BRep_Builder builder;
    TopoDS_Shape short_gear,wide_gear;
    check(BRepTools::Read(short_gear,(folder/"gear-20-10-placed.brep").string().c_str(),builder),"Missing short gear fixture");
    check(BRepTools::Read(wide_gear,(folder/"gear-20-20.brep").string().c_str(),builder),"Missing wide gear fixture");
    compare(short_gear,"short placed");compare(wide_gear,"wide centred");
    gp_Trsf transform;transform.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(1,2,3)),.37);
    transform.SetTranslationPart(gp_Vec(103,-47,29));
    compare(BRepBuilderAPI_Transform(short_gear,transform,true).Shape(),"rotated and translated");
    GProp_GProps unused;double volume{};
    check(!spline_span_volume_properties(BRepPrimAPI_MakeCylinder(4,7).Shape(),unused,volume),"Analytic cylinder bypassed its existing integration path");
    TopoDS_Compound repeated;builder.MakeCompound(repeated);builder.Add(repeated,short_gear);
    builder.Add(repeated,short_gear.Moved(TopLoc_Location(transform)));
    check(!spline_span_volume_properties(repeated,unused,volume),"Repeated solid bypassed established shared-solid accounting");
    std::cout<<"PASS analytic and repeated-solid fallback guards"<<std::endl;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
