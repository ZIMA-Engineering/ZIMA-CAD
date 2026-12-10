// Independent analytic position/derivative oracle for the production screw law.
#include "../modules/kernel_occt/src/bounded_screw_surface.hpp"
#include <iostream>
#include <iomanip>
#include <numbers>
#include <Standard_Failure.hxx>
int main(){try{
    std::cout<<std::setprecision(12);
    unsigned cases=0,multiple=0;double worst=0;
    for(double scale:{.01,1.,1000.})for(double angle:{0.,.1,-.1,2.,-2.,10.,-10.,30.})for(bool placed:{false,true}){
        NCollection_Array1<gp_Pnt> poles(1,3);poles(1)={scale,0,0};poles(2)={scale,scale,0};poles(3)={0,scale,0};
        NCollection_Array1<double> weights(1,3);weights(1)=weights(3)=1;weights(2)=std::sqrt(.5);
        NCollection_Array1<double> knots(1,2);knots(1)=0;knots(2)=1;
        NCollection_Array1<int> mult(1,2);mult(1)=mult(2)=3;
        Handle(Geom_BSplineCurve) curve=new Geom_BSplineCurve(poles,weights,knots,mult,2);
        gp_Ax1 axis({0,0,0},{0,0,1});
        if(placed){gp_Trsf frame;frame.SetRotation(gp_Ax1({0,0,0},{1,2,3}),.7);frame.SetTranslationPart({14*scale,-7*scale,3*scale});curve->Transform(frame);axis.Transform(frame);}
        const double length=scale*17,tolerance=scale*1e-6;
        const auto result=zima::kernel::bounded_screw::screw_surface(curve,axis,length,angle,tolerance);
        if(result.error_bound>tolerance)throw std::runtime_error("Reported bound exceeds requested tolerance");
        ++cases;multiple+=result.intervals>1;double error=0;
        for(int iu=0;iu<=19;++iu)for(unsigned iv=0;iv<=result.intervals*97;++iv){
            const double u=iu/19.,v=double(iv)/(result.intervals*97);
            gp_Trsf rotation;rotation.SetRotation(axis,angle*v);
            const auto expected=curve->Value(u).Transformed(rotation).Translated(gp_Vec(axis.Direction())*(length*v));
            const auto actual=result.surface->Value(u,v);error=std::max(error,actual.Distance(expected));
            if(actual.Distance(expected)>result.error_bound+scale*1e-12)throw std::runtime_error("Analytic screw position exceeds its bound");
        }
        // All join derivatives must agree with the exact rigid screw motion.
        for(unsigned j=0;j<=result.intervals;++j){const double v=double(j)/result.intervals;
            for(double u:{0.,.137,.5,.913,1.}){
                gp_Trsf rotation;rotation.SetRotation(axis,angle*v);
                const auto p=curve->Value(u).Transformed(rotation);
                const auto derivative=gp_Vec(axis.Direction()).Crossed(gp_Vec(axis.Location(),p))*angle+gp_Vec(axis.Direction())*length;
                gp_Pnt point;gp_Vec du,dv;result.surface->D1(u,v,point,du,dv);
                if((dv-derivative).Magnitude()>scale*1e-7*std::max(1.,std::abs(angle)))throw std::runtime_error("Screw endpoint derivative mismatch");
            }
        }
        worst=std::max(worst,error/tolerance);
        std::cout<<"screw,"<<scale<<','<<angle<<','<<placed<<','<<result.degree<<','<<result.intervals<<','<<error<<','<<result.error_bound<<'\n';
    }
    if(!multiple)throw std::runtime_error("No multiple-interval case exercised");
    std::cout<<"PASS "<<cases<<" screw cases, "<<multiple<<" multiple-interval cases, max tolerance fraction "<<worst<<'\n';
    return 0;
}catch(const Standard_Failure& e){std::cerr<<e.GetMessageString()<<'\n';return 1;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
