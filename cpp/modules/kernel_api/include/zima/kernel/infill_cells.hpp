#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <cmath>
#include <stdexcept>

namespace zima::kernel {
// Pitch is the normal distance between adjacent rib centre lines.
// The hexagon's apothem is half the clear pitch. Integer cell addresses
// remain attached to the placed lattice when its clipping boundary changes.
template<class Emit>
void infill_cells(const InfillParameters& p,double xmin,double ymin,double xmax,double ymax,Emit emit){
    const bool ribs=p.pattern==InfillPattern::Ribs,hex=p.pattern==InfillPattern::Honeycomb;
    if(!std::isfinite(p.pitch)||!std::isfinite(p.rib)||!std::isfinite(p.wall)||
       p.wall<.001||p.rib<.001||p.pitch-p.rib<.001||(!ribs&&!hex&&p.pattern!=InfillPattern::Grid))
        throw std::invalid_argument("Invalid internal infill parameters");
    const double r=(p.pitch-p.rib)*.5,h=hex?r/std::sqrt(3.):r,dy=hex?p.pitch*std::sqrt(3.)*.5:p.pitch;
    const auto index=[](double v){
        if(!std::isfinite(v)||std::abs(v)>1.e12)throw std::invalid_argument("Invalid internal infill parameters");
        return static_cast<long long>(std::floor(v));
    };
    const auto first=ribs?0:index(ymin/dy)-1,last=ribs?0:index(ymax/dy)+1;
    const auto left=index(xmin/p.pitch)-1,right=index(xmax/p.pitch)+1;
    if(double(last-first+1)*(right-left+1)>10000.)
        throw std::invalid_argument("Too many infill cells. Increase the pitch.");
    for(auto j=first;j<=last;++j){
        const double y=j*dy;
        if(!ribs&&(y+(hex?2*h:r)<=ymin||y-(hex?2*h:r)>=ymax))continue;
        for(auto i=left;i<=right;++i){
            const double x=(i+(hex&&j%2?.5:0.))*p.pitch;
            if(x+r<=xmin||x-r>=xmax)continue;
            if(hex)emit(i,j,std::vector<Vec3>{{x-r,y-h,0},{x,y-2*h,0},{x+r,y-h,0},
                                             {x+r,y+h,0},{x,y+2*h,0},{x-r,y+h,0}});
            else{
                const double a=ribs?ymin:y-r,b=ribs?ymax:y+r;
                emit(i,j,std::vector<Vec3>{{x-r,a,0},{x+r,a,0},{x+r,b,0},{x-r,b,0}});
            }
        }
    }
}
}
