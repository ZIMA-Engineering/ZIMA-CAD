#include <BRepAdaptor_Surface.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <GeomConvert.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_RectangularTrimmedSurface.hxx>
#include <NCollection_Array1.hxx>
#include <numbers>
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
#include <Geom_OffsetSurface.hxx>
#include <Geom2d_BSplineCurve.hxx>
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
#include "../modules/kernel_occt/src/rectangular_spline_spans.hpp"
using zima::kernel::rectangular_spline_spans;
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
TopoDS_Face offset_cylinder_side(double offset,bool curved=false,bool backtracking=false) {
    const auto cylinder=new Geom_CylindricalSurface(gp_Ax3{},4.);
    const auto basis=GeomConvert::SurfaceToBSplineSurface(
        new Geom_RectangularTrimmedSurface(cylinder,0.,2*std::numbers::pi,0.,7.));
    double u0,u1,v0,v1;basis->Bounds(u0,u1,v0,v1);
    basis->InsertVKnot(v0+(v1-v0)*2./7.,1,1e-12);basis->InsertVKnot(v0+(v1-v0)*5./7.,1,1e-12);
    const auto surface=new Geom_OffsetSurface(basis,offset);
    auto face=BRepBuilderAPI_MakeFace(surface,u0,u1,v0,v1,Precision::Confusion()).Face();
    // Replace a horizontal straight trim with its exact quadratic spline.
    // The rejection variants keep the same endpoints but change the interior.
    for(TopExp_Explorer it(face,TopAbs_EDGE);it.More();it.Next()) {
        const auto edge=TopoDS::Edge(it.Current());BRepAdaptor_Curve2d curve(edge,face);
        const auto a=curve.Value(curve.FirstParameter()),b=curve.Value(curve.LastParameter());
        if(std::abs(a.Y()-b.Y())>1e-12||std::abs(a.X()-b.X())<1.)continue;
        NCollection_Array1<gp_Pnt2d> poles(1,3);poles(1)=a;poles(3)=b;
        poles(2)=gp_Pnt2d((a.X()+b.X())/2.,a.Y()+(curved?.01:0.));
        if(backtracking)poles(2)=gp_Pnt2d(a.X()+2*(b.X()-a.X()),a.Y());
        NCollection_Array1<double> knots(1,2);knots(1)=curve.FirstParameter();knots(2)=curve.LastParameter();
        NCollection_Array1<int> multiplicities(1,2);multiplicities(1)=multiplicities(2)=3;
        const auto trim=new Geom2d_BSplineCurve(poles,knots,multiplicities,2);
        BRep_Builder builder;builder.UpdateEdge(edge,trim,face,Precision::Confusion());
        return face;
    }
    throw std::runtime_error("Offset fixture has no horizontal trim");
}
void verify_flux_contributions() {
    const auto plane=BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(3,5,11),gp_Dir(1,2,3)),2.,5.,1.,8.).Face();
    const auto cylinder=BRepBuilderAPI_MakeFace(new Geom_CylindricalSurface(gp_Ax3{},4.),.2,1.3,2.,5.,Precision::Confusion()).Face();
    for(auto face:{plane,cylinder})for(bool reverse:{false,true})for(const auto origin:{gp_Pnt{},gp_Pnt(-5,7,3)}) {
        if(reverse)face.Reverse();
        const auto actual=rectangular_surface_integrals::calculate(face,origin);
        check(actual.has_value(),"Certified flux contribution did not converge");
        BRepGProp_Face support(face);BRepGProp_Domain trim(face);
        BRepGProp_Vinert expected;expected.SetLocation(origin);expected.Perform(support,trim,1e-12);
        const auto near=[](double a,double b) {
            if(std::abs(a-b)>1e-9*std::max({1.,std::abs(a),std::abs(b)})) {
                std::cerr<<std::setprecision(17)<<"contribution actual="<<a<<" expected="<<b<<std::endl;
                throw std::runtime_error("Flux contribution changed the established moment convention");
            }
        };
        near(actual->Mass(),expected.Mass());
        for(int i=1;i<=3;++i) {
            near(actual->CentreOfMass().Coord(i),expected.CentreOfMass().Coord(i));
            for(int j=1;j<=3;++j)near(actual->MatrixOfInertia()(i,j),expected.MatrixOfInertia()(i,j));
        }
    }
    std::cout<<"PASS independent oriented face contribution conventions"<<std::endl;
}
void verify_offset_spans() {
    check(rectangular_spline_spans(offset_cylinder_side(2.,true)).empty(),"Curved spline trim was treated as straight");
    check(rectangular_spline_spans(offset_cylinder_side(2.,false,true)).empty(),"Backtracking spline trim was accepted");
    const auto near=[](double a,double b) {
        if(std::abs(a-b)>1e-9*std::max({1.,std::abs(a),std::abs(b)})) {
            std::cerr<<std::setprecision(17)<<"offset integral actual="<<a<<" expected="<<b<<std::endl;
            throw std::runtime_error("Offset integral disagrees with independent cylinder equations");
        }
    };
    for(const double offset:{-2.,0.,2.}) {
        const double radius=4.+offset,height=7.;
        const auto side=offset_cylinder_side(offset);
        const auto patches=rectangular_spline_spans(side);
        check(patches.size()==9,"Offset spline domain was not split at both basis knot directions");
        const auto cylinder=BRepPrimAPI_MakeCylinder(radius,height).Shape();
        // Integrate an analytically closed boundary. Its exact offset skin
        // and analytic planar caps need no approximate edge sewing for this
        // quadrature test; actual solid validity is checked by model tests.
        BRep_Builder builder;TopoDS_Compound shape;builder.MakeCompound(shape);builder.Add(shape,side);
        for(TopExp_Explorer it(cylinder,TopAbs_FACE);it.More();it.Next())
            if(BRepAdaptor_Surface(TopoDS::Face(it.Current())).GetType()==GeomAbs_Plane)builder.Add(shape,it.Current());
        check(BRepCheck_Analyzer(shape).IsValid(),"Offset boundary fixture is invalid");
        GProp_GProps properties;double volume{};
        check(spline_span_volume_properties(shape,properties,volume),"Offset cylinder skipped span integration");
        const double expected=std::numbers::pi*radius*radius*height;
        near(volume,expected);near(properties.Mass(),expected);
        const auto center=properties.CentreOfMass();near(center.X(),0.);near(center.Y(),0.);near(center.Z(),height/2.);
        const auto inertia=properties.MatrixOfInertia();
        near(inertia(1,1),expected*(3*radius*radius+height*height)/12.);
        near(inertia(2,2),inertia(1,1));near(inertia(3,3),expected*radius*radius/2.);
        near(inertia(1,2),0.);near(inertia(1,3),0.);near(inertia(2,3),0.);
        compare(shape,"offset cylinder");
        gp_Trsf transform;transform.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(1,2,3)),.37);
        transform.SetTranslationPart(gp_Vec(103,-47,29));
        const auto placed=BRepBuilderAPI_Transform(shape,transform,true).Shape();
        GProp_GProps moved;double moved_volume{};
        check(spline_span_volume_properties(placed,moved,moved_volume),"Placed offset lost its basis spans");
        near(moved_volume,expected);const auto expected_center=center.Transformed(transform),actual_center=moved.CentreOfMass();
        near(actual_center.X(),expected_center.X());near(actual_center.Y(),expected_center.Y());near(actual_center.Z(),expected_center.Z());
        const auto rotated=transform.VectorialPart()*inertia*transform.VectorialPart().Transposed();
        for(int i=1;i<=3;++i)for(int j=1;j<=3;++j)near(moved.MatrixOfInertia()(i,j),rotated(i,j));
        compare(placed,"placed offset cylinder");
    }
    std::cout<<"PASS offset sides, exact spline trims, rejection guards and analytic moments"<<std::endl;
}
int main(){try{
    verify_flux_contributions();verify_offset_spans();
    if(std::getenv("ZIMA_TEST_OFFSET_SPANS_ONLY"))return 0;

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
