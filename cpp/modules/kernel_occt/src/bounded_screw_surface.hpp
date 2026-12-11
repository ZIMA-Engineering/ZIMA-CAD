#pragma once
// Constant-pitch screw surface with an explicit rotational approximation bound.
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <NCollection_Array2.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zima::kernel::bounded_screw {
struct ScrewSurface {
    Handle(Geom_BSplineSurface) surface;
    double error_bound{};
    unsigned intervals{};
    unsigned degree{};
};
inline ScrewSurface screw_surface(const Handle(Geom_BSplineCurve)& curve,
        const gp_Ax1& axis,double length,double angle,double tolerance,double common_radius=0,
        unsigned maximum_degree=25) {
    if(curve.IsNull()||curve->IsPeriodic()||!std::isfinite(length)||length==0||
            !std::isfinite(angle)||!std::isfinite(tolerance)||tolerance<=0||
            maximum_degree<5||maximum_degree>25||maximum_degree%2==0)
        throw std::invalid_argument("Invalid bounded screw surface input");
    const gp_Vec direction(axis.Direction());
    double radius=0,magnitude=std::max({1.,std::abs(axis.Location().X()),std::abs(axis.Location().Y()),std::abs(axis.Location().Z()),std::abs(length)});
    for(int u=1;u<=curve->NbPoles();++u) {
        if(!std::isfinite(curve->Weight(u))||curve->Weight(u)<=0)
            throw std::invalid_argument("Screw surface requires positive rational weights");
        radius=std::max(radius,gp_Vec(axis.Location(),curve->Pole(u)).Crossed(direction).Magnitude());
        magnitude=std::max({magnitude,std::abs(curve->Pole(u).X()),std::abs(curve->Pole(u).Y()),std::abs(curve->Pole(u).Z())});
    }
    radius=std::max(radius,common_radius);
    unsigned degree=5;
    const auto motion_bound=[&](unsigned d,double span) {
        if(radius==0||span==0)return 0.;
        return std::exp(std::log(radius)+(d+1)*std::log(std::abs(span)/2)-std::lgamma(d+2.));
    };
    while(degree<maximum_degree&&motion_bound(degree,angle)>tolerance*.9)degree+=2;
    const double limit=radius>0?2*std::exp((std::log(tolerance*.9/radius)+std::lgamma(degree+2.))/(degree+1)):1;
    const double count=std::max(1.,std::ceil(std::abs(angle)/limit));
    if(count>100000)throw std::invalid_argument("Screw surface exceeds its bounded construction capacity");
    const unsigned intervals=static_cast<unsigned>(count);
    const double step=1./intervals;
    NCollection_Array2<gp_Pnt> poles(1,curve->NbPoles(),1,degree*intervals+1);
    NCollection_Array2<double> weights(1,curve->NbPoles(),1,degree*intervals+1);
    NCollection_Array1<double> knots(1,intervals+1);
    NCollection_Array1<int> multiplicities(1,intervals+1);
    for(unsigned j=0;j<=intervals;++j) {
        const double v=double(j)/intervals;
        knots.SetValue(j+1,v);multiplicities.SetValue(j+1,j==0||j==intervals?degree+1:degree);
        gp_Trsf rotation;rotation.SetRotation(axis,angle*v);
        for(int u=1;u<=curve->NbPoles();++u) {
            const auto rotated=curve->Pole(u).Transformed(rotation);
            const auto point=rotated.Translated(direction*(length*v));
            const auto put=[&](unsigned index,const gp_Pnt& p) {
                poles.SetValue(u,index,p);weights.SetValue(u,index,curve->Weight(u));
            };
            put(degree*j+1,point);
            for(unsigned offset=1;offset<=(degree-1)/2;++offset)for(int sign:{-1,1}) {
                if((j==0&&sign<0)||(j==intervals&&sign>0))continue;
                gp_Vec derivative(axis.Location(),rotated),delta;
                double coefficient=1;
                for(unsigned k=1;k<=offset;++k) {
                    derivative=direction.Crossed(derivative)*angle;
                    coefficient*=double(offset-k+1)/(k*(degree-k+1))*step*sign;
                    delta+=(derivative+(k==1?direction*length:gp_Vec{}))*coefficient;
                }
                put(degree*j+1+sign*static_cast<int>(offset),point.Translated(delta));
            }
        }
    }
    Handle(Geom_BSplineSurface) surface=new Geom_BSplineSurface(poles,weights,curve->Knots(),knots,
        curve->Multiplicities(),multiplicities,curve->Degree(),degree,false,false);
    // Both first and second derivatives agree at each join. Remove redundant
    // knots without refitting the authored section or changing its U identity.
    const double rounding=std::max(magnitude,radius)*1e-12;
    for(unsigned j=2;j<=intervals;++j)
        // C2 is sufficient for the kernel. Removing all analytically redundant
        // high-order knots magnifies roundoff for large angular spans.
        if(!surface->RemoveVKnot(j,degree-2,rounding))throw std::runtime_error("Screw surface lost endpoint derivative continuity");
    const double bound=motion_bound(degree,angle*step)+rounding*intervals;
    if(!std::isfinite(bound)||bound>tolerance)
        throw std::runtime_error("Screw surface cannot meet the requested tolerance");
    return {surface,bound,intervals,degree};
}
}
