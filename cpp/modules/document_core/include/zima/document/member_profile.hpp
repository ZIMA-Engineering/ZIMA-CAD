#pragma once
#include <zima/document/part_document.hpp>
#include <zima/document/physical_properties.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::document {
// Resolve exactly the same closed boundaries as a solid extrusion without
// creating a feature, evaluating a solid or modifying the source document.
kernel::ExtrusionRequest section_boundaries(const sketcher::Sketch&);

namespace section_math {
using Loop=std::vector<SectionVertex>;
inline void ensure(bool ok){
    if(!ok)throw std::invalid_argument("Invalid member section");
}
inline Loop outline(const kernel::ExtrusionRequest::ProfileLoop& src,const sketcher::Sketch& sk,double mm){
    using E=kernel::ExtrusionRequest;
    const auto point=[&](kernel::Vec3 p){
        auto a=sk.local_point(p);return SectionVertex{a[0]*mm,a[1]*mm};
    };
    Loop out;
    std::visit([&](const auto& shape){
        using S=std::decay_t<decltype(shape)>;
        if constexpr(std::is_same_v<S,E::CircleProfile>){
            auto c=point(shape.center);
            out.push_back({c.y+shape.radius*mm,c.z,c.y,c.z,2*std::numbers::pi});
        }else if constexpr(std::is_same_v<S,E::PolygonProfile>){
            for(auto p:shape.vertices)out.push_back(point(p));
        }else if constexpr(std::is_same_v<S,E::CurvedProfile>){
            constexpr double turn=2*std::numbers::pi;
            SectionVertex last;
            for(const auto& item:shape.curves)std::visit([&](const auto& curve){
                using C=std::decay_t<decltype(curve)>;
                if constexpr(std::is_same_v<C,E::LineCurve>||std::is_same_v<C,E::ArcCurve>){
                    auto a=point(curve.start),b=point(curve.end);
                    ensure(out.empty()||std::hypot(a.y-last.y,a.z-last.z)<1e-6);
                    if constexpr(std::is_same_v<C,E::ArcCurve>){
                        auto m=point(curve.middle);
                        const double u=m.y-a.y,v=m.z-a.z,x=b.y-a.y,y=b.z-a.z;
                        const double det=2*(u*y-v*x);
                        ensure(std::abs(det)>1e-16);
                        a.cy=a.y+((u*u+v*v)*y-(x*x+y*y)*v)/det;
                        a.cz=a.z+((x*x+y*y)*u-(u*u+v*v)*x)/det;
                        const double start=std::atan2(a.z-a.cz,a.y-a.cy);
                        auto angle=[&](const auto& p){return std::fmod(std::atan2(p.z-a.cz,p.y-a.cy)-start+turn,turn);};
                        a.sweep=angle(b);
                        if(angle(m)>a.sweep)a.sweep-=turn;
                    }
                    out.push_back(a);last=b;
                }else ensure(false);
            },item);
            ensure(!out.empty()&&std::hypot(last.y-out.front().y,last.z-out.front().z)<1e-6);
        }else ensure(false);
    },src);
    ensure(!out.empty());return out;
}

// Green's theorem. Integrate exact parametric edges, splitting circular arcs
// at most every 45 degrees. The 16-point Gauss rule integrates polynomials
// through degree 31 and the smooth arc terms to floating point precision.
inline std::array<double,6> integrals(const Loop& edges){
    std::array<double,6> out{};
    constexpr double x[]={.09501250983763744,.2816035507792589,.4580167776572274,.6178762444026438,
        .755404408355003,.8656312023878318,.9445750230732326,.9894009349916499};
    constexpr double w[]={.1894506104550685,.1826034150449236,.1691565193950025,.1495959888165767,
        .1246289712555339,.0951585116824928,.06225352393864789,.0271524594117541};
    for(std::size_t k=0;k<edges.size();++k){
        const auto& a=edges[k];const auto& b=edges[(k+1)%edges.size()];
        const int steps=std::max(1,int(std::ceil(std::abs(a.sweep)*4/std::numbers::pi)));
        for(int p=0;p<steps;++p)for(int j=0;j<8;++j)for(int sign:{-1,1}){
            const double t=(p+(.5+.5*sign*x[j]))/steps;
            double dy=b.y-a.y,dz=b.z-a.z,y=a.y+t*dy,z=a.z+t*dz;
            if(a.sweep){
                const double c=std::cos(a.sweep*t),s=std::sin(a.sweep*t);
                const double u=(a.y-a.cy)*c-(a.z-a.cz)*s,v=(a.y-a.cy)*s+(a.z-a.cz)*c;
                y=a.cy+u;z=a.cz+v;dy=-a.sweep*v;dz=a.sweep*u;
            }
            const double jac=(y*dz-z*dy)*w[j]/(2*steps);
            out[0]+=jac/2;out[1]+=y*jac/3;out[2]+=z*jac/3;
            out[3]+=z*z*jac/4;out[4]+=y*y*jac/4;out[5]+=y*z*jac/4;
        }
    }
    return out;
}
inline void properties(TrussProfile& p){
    ensure(!p.loops.empty()&&!p.loops.front().empty());
    const auto shift=[&](double u,double v){
        for(auto& loop:p.loops)for(auto& pt:loop){
            pt.y-=u;pt.z-=v;
            if(pt.sweep){pt.cy-=u;pt.cz-=v;}
        }
    };
    const auto sum=[&]{
        std::array<double,6> total{};
        for(const auto& loop:p.loops){
            const auto part=integrals(loop);
            ensure(std::abs(part[0])>1e-12);
            const int sign=(&loop==&p.loops.front()?1:-1)*(part[0]>0?1:-1);
            for(int i=0;i<6;++i)total[i]+=part[i]*sign;
        }
        ensure(total[0]>1e-12);return total;
    };
    shift(p.loops.front().front().y,p.loops.front().front().z);
    const auto first=sum();
    shift(first[1]/first[0],first[2]/first[0]);
    const auto [area,sy,sz,iy,iz,iyz]=sum();
    // Pick the principal axis closest to the authored horizontal. Keep the
    // authored axes for a rotationally symmetric or already diagonal tensor.
    double theta=std::abs(iyz)<1e-13*(iy+iz)?0.:.5*std::atan2(-2*iyz,iy-iz);
    theta=std::remainder(theta,std::numbers::pi/2);
    const double delta=(iy-iz)*.5*std::cos(2*theta)-iyz*std::sin(2*theta);
    p.area_mm2=area;p.iy_mm4=(iy+iz)*.5+delta;p.iz_mm4=(iy+iz)*.5-delta;
    p.principal_deg=theta*180/std::numbers::pi;
    ensure(p.iy_mm4>0&&p.iz_mm4>0&&std::isfinite(p.iy_mm4+p.iz_mm4));
}
} // namespace section_math

inline TrussProfile read_member_profile(const PartDocument& part,std::string name,const sketcher::Sketch** source=nullptr){
    using namespace section_math;
    const auto& bodies=part.body_history.bodies();ensure(!bodies.empty());
    const auto& body=bodies.front();
    ensure(!body.suppressed&&body.scope.placement.reference_valid);
    for(std::size_t i=0;i<body.cursor&&i<body.entries.size();++i){
        const auto& id=body.entries[i].id;
        for(const auto& sk:part.sketches){
            if((sk.owner_container_id.empty()?sk.id:sk.owner_container_id)!=id)continue;
            ensure(!sk.suppressed&&!part.reference_errors.contains(id)&&!part.reference_errors.contains(sk.id)&&
                !std::ranges::any_of(sk.external_references,[](const auto& r){return r.broken;}));
            const auto owner=std::ranges::find(part.history,id,&HistoryContainer::id);
            ensure(owner==part.history.end()||(!owner->suppressed&&owner->placement.reference_valid));
            auto req=section_boundaries(sk);
            ensure(req.additional_profile_regions.empty()&&!req.wall);
            const auto mm=length_unit_mm(part.document_units.at("Length"));
            TrussProfile p;p.name=std::move(name);
            p.loops.push_back(outline(req.outer_profile,sk,mm));
            for(const auto& hole:req.inner_profiles)p.loops.push_back(outline(hole,sk,mm));
            properties(p);if(source)*source=&sk;return p;
        }
    }
    throw std::invalid_argument("Missing member profile sketch");
}
} // namespace zima::document
