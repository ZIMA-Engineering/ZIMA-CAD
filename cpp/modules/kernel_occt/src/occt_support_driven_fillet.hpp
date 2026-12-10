#pragma once
#include <BRepFeat_SplitShape.hxx>
#include <GeomConvert.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <ShapeFix_Edge.hxx>
#include <ShapeFix_Face.hxx>
#include <GeomFill_Frenet.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <Geom_ToroidalSurface.hxx>
#include <Geom_Circle.hxx>
#include <GeomConvert_CompCurveToBSplineCurve.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepOffsetAPI_NormalProjection.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <NCollection_HArray1.hxx>

// Private construction for routes whose support angle changes along the spine.
// Offset intersections define the centers; exact support contacts trim the
// radius envelope. The caller owns material operations, terminal choices and
// persistent ancestry. No complete OCCT Fillet builder is used here.
namespace zima::kernel::support_driven_fillet {
struct Support {
    TopoDS_Face face;
    occ::handle<Geom_Surface> surface;
    occ::handle<Geom_Surface> offset;
    bool collapsed{};
};
struct Segment {
    TopoDS_Edge source;
    std::array<Support,2> supports;
    occ::handle<Geom_Curve> centers;
    gp_Pnt start,end;
    double first{},last{};
    bool collapsed{};
};
struct Result { TopoDS_Shape solid;std::vector<TopoDS_Face> faces;bool replace_support_contacts{}; };
// Keep the accurate 3D contact curve fixed. Refine its UV representation using
// the surface metric, and measure interpolation error back in 3D millimetres.
inline void precise_pcurve(const TopoDS_Edge& edge,const TopoDS_Face& face,double tolerance) {
    double a,b,pa,pb;const auto curve=BRep_Tool::Curve(edge,a,b);
    const auto previous=BRep_Tool::CurveOnSurface(edge,face,pa,pb);
    const auto surface=BRep_Tool::Surface(face);
    if(curve.IsNull()||previous.IsNull()||BRep_Tool::Degenerated(edge))return;
    struct Sample{double t;gp_Pnt2d uv;gp_Vec2d derivative;};
    const auto sample=[&](double t) {
        gp_Pnt point;gp_Vec tangent;curve->D1(t,point,tangent);
        auto uv=previous->Value(t);
        const auto project=[&] {
            GeomAPI_ProjectPointOnSurf projection(point,surface,1.e-10);
            if(!projection.NbPoints())throw std::runtime_error("Contact projection missing");
            double u,v;projection.LowerDistanceParameters(u,v);return gp_Pnt2d(u,v);
        };
        for(int iteration=0;iteration<24;++iteration) {
            gp_Pnt p;gp_Vec du,dv;surface->D1(uv.X(),uv.Y(),p,du,dv);
            const gp_Vec error(p,point);const double aa=du.SquareMagnitude(),bb=dv.SquareMagnitude(),ab=du.Dot(dv),det=aa*bb-ab*ab;
            if(det<1.e-24){uv=project();break;}
            const double x=(error.Dot(du)*bb-error.Dot(dv)*ab)/det,y=(error.Dot(dv)*aa-error.Dot(du)*ab)/det;
            uv.SetCoord(uv.X()+x,uv.Y()+y);
            if((du*x+dv*y).Magnitude()<1.e-12)break;
        }
        gp_Pnt p;gp_Vec du,dv;surface->D1(uv.X(),uv.Y(),p,du,dv);
        if(p.Distance(point)>20.*tolerance){uv=project();surface->D1(uv.X(),uv.Y(),p,du,dv);}
        if(p.Distance(point)>20.*tolerance){
            if(std::getenv("ZIMA_CPP_FILLET_END_TRACE"))
                std::fprintf(stderr,"Contact projection error=%.15g t=%.15g range=%.15g/%.15g uv=%.15g/%.15g support=%d point=%.15g/%.15g/%.15g\n",p.Distance(point),t,a,b,uv.X(),uv.Y(),int(BRepAdaptor_Surface(face).GetType()),point.X(),point.Y(),point.Z());
            throw std::runtime_error("Contact pcurve leaves geometric support");
        }
        const double aa=du.SquareMagnitude(),bb=dv.SquareMagnitude(),ab=du.Dot(dv),det=aa*bb-ab*ab;
        if(det<1.e-24)throw std::runtime_error("Contact surface parameterization is singular");
        return Sample{t,uv,gp_Vec2d((tangent.Dot(du)*bb-tangent.Dot(dv)*ab)/det,(tangent.Dot(dv)*aa-tangent.Dot(du)*ab)/det)};
    };
    std::vector<Sample> nodes{sample(a)};
    const auto refine=[&](auto&& self,Sample p,Sample q,int depth)->void {
        const double dt=q.t-p.t;const auto c=p.uv.Translated(p.derivative*(dt/3.)),d=q.uv.Translated(q.derivative*(-dt/3.));
        double error=0.;
        for(double fraction:{.2,.4,.5,.6,.8}) {
            const double one=1.-fraction;
            const auto uv=p.uv.XY()*(one*one*one)+c.XY()*(3.*one*one*fraction)+d.XY()*(3.*one*fraction*fraction)+q.uv.XY()*(fraction*fraction*fraction);
            const auto actual=sample(p.t+dt*fraction);
            error=std::max(error,surface->Value(uv.X(),uv.Y()).Distance(surface->Value(actual.uv.X(),actual.uv.Y())));
        }
        if(error>tolerance*.1) {
            if(depth==30||nodes.size()>4096){throw std::runtime_error("Contact pcurve did not converge");}
            const auto middle=sample((p.t+q.t)*.5);self(self,p,middle,depth+1);self(self,middle,q,depth+1);return;
        }
        nodes.push_back(q);
    };
    refine(refine,nodes.front(),sample(b),0);
    NCollection_Array1<gp_Pnt2d> poles(1,3*int(nodes.size())-2);
    NCollection_Array1<double> knots(1,int(nodes.size()));NCollection_Array1<int> multiplicities(1,int(nodes.size()));
    poles(1)=nodes.front().uv;
    for(std::size_t i=0;i<nodes.size();++i){knots(int(i)+1)=nodes[i].t;multiplicities(int(i)+1)=i==0||i+1==nodes.size()?4:3;}
    for(std::size_t i=1;i<nodes.size();++i){const auto& p=nodes[i-1];const auto& q=nodes[i];const double dt=(q.t-p.t)/3.;poles(3*int(i)-1)=p.uv.Translated(p.derivative*dt);poles(3*int(i))=q.uv.Translated(q.derivative*(-dt));poles(3*int(i)+1)=q.uv;}
    occ::handle<Geom2d_Curve> refined=new Geom2d_BSplineCurve(poles,knots,multiplicities,3);
    BRep_Builder builder;builder.UpdateEdge(edge,refined,face,tolerance);builder.Range(edge,face,a,b);

}
inline std::pair<double,gp_Pnt> nearest_on_curve(const gp_Pnt& point,const occ::handle<Geom_Curve>& curve) {
    GeomAPI_ProjectPointOnCurve projection(point,curve);
    double u=0.,distance=1.e100;gp_Pnt p;
    if(projection.NbPoints()){u=projection.LowerDistanceParameter();p=projection.NearestPoint();distance=p.Distance(point);}
    for(const double parameter:{curve->FirstParameter(),curve->LastParameter()})if(std::isfinite(parameter)&&std::abs(parameter)<1.e50) {
        const auto candidate=curve->Value(parameter);
        if(candidate.Distance(point)<distance){u=parameter;p=candidate;distance=p.Distance(point);}
    }
    if(distance==1.e100)throw std::runtime_error("No nearest curve point");
    return {u,p};
}
inline occ::handle<Geom_BSplineCurve> joined(occ::handle<Geom_Curve> a,occ::handle<Geom_Curve> b,double tolerance) {
    GeomConvert_CompCurveToBSplineCurve join(new Geom_TrimmedCurve(a,a->FirstParameter(),a->LastParameter()));
    if(!join.Add(new Geom_TrimmedCurve(b,b->FirstParameter(),b->LastParameter()),tolerance,true,true,1))throw std::runtime_error("Join curves failed");
    return join.BSplineCurve();
}
inline occ::handle<Geom_Curve> connected_intersection(const GeomAPI_IntSS& intersection,int seed,double tolerance,const std::array<gp_Pnt,2>* required=nullptr) {
    occ::handle<Geom_Curve> result=intersection.Line(seed);
    std::set<int> used{seed};
    for(int step=0;step<intersection.NbLines();++step) {
        if(required&&nearest_on_curve((*required)[0],result).second.Distance((*required)[0])<10.*tolerance&&nearest_on_curve((*required)[1],result).second.Distance((*required)[1])<10.*tolerance)return result;
        bool changed=false;
        for(bool first:{false,true}) {
            auto endpoint=result->Value(first?result->FirstParameter():result->LastParameter());
            std::vector<int> candidates;
            for(int k=1;k<=intersection.NbLines();++k)if(!used.contains(k)) {
                const auto c=intersection.Line(k);
                if(endpoint.Distance(c->Value(c->FirstParameter()))<tolerance||endpoint.Distance(c->Value(c->LastParameter()))<tolerance)candidates.push_back(k);
            }
            if(candidates.size()!=1)continue;
            const int next=candidates.front();auto c=occ::down_cast<Geom_Curve>(intersection.Line(next)->Copy());
            if(first)result->Reverse();
            endpoint=result->Value(result->LastParameter());
            if(endpoint.Distance(c->Value(c->LastParameter()))<endpoint.Distance(c->Value(c->FirstParameter())))c->Reverse();
            result=joined(result,c,tolerance);used.insert(next);changed=true;
            if(first)result->Reverse();
        }
        if(!changed)break;
    }
    return result;
}

inline gp_Dir normal(const TopoDS_Face& face,const gp_Pnt& point) {
    BRepAdaptor_Surface surface(face);
    gp_Dir result;
    if(surface.GetType()==GeomAbs_Plane) {
        result=surface.Plane().Axis().Direction();
        if(!surface.Plane().Position().Direct())result.Reverse();
    }
    else if(surface.GetType()==GeomAbs_Torus) {
        const auto torus=surface.Torus();const gp_Vec axis(torus.Axis().Direction());
        auto radial=gp_Vec(torus.Location(),point);radial-=axis*radial.Dot(axis);
        const auto spine=torus.Location().Translated(radial.Normalized()*torus.MajorRadius());
        result=gp_Dir(gp_Vec(spine,point));
        if(!torus.Position().Direct())result.Reverse();
    } else {
        const auto cylinder=surface.Cylinder();
        const gp_Vec axis(cylinder.Axis().Direction());
        const auto on_axis=cylinder.Location().Translated(axis*
            gp_Vec(cylinder.Location(),point).Dot(axis));
        result=gp_Dir(gp_Vec(on_axis,point));
        if(!cylinder.Position().Direct())result.Reverse();
    }
    if(face.Orientation()==TopAbs_REVERSED)result.Reverse();
    return result;
}
inline gp_Pnt center_guess(const Segment& segment,const gp_Pnt& point,
        double signed_radius) {
    const gp_Vec first(normal(segment.supports[0].face,point));
    const gp_Vec second(normal(segment.supports[1].face,point));
    return point.Translated((first+second)*
        (signed_radius/(1.+first.Dot(second))));
}
inline Support support(const TopoDS_Face& face,double distance) {
    BRepAdaptor_Surface surface(face);
    double signed_distance=face.Orientation()==TopAbs_REVERSED?-distance:distance;
    Support result;result.face=face;
    if(surface.GetType()==GeomAbs_Plane) {
        auto plane=surface.Plane();result.surface=new Geom_Plane(plane);
        if(!plane.Position().Direct())signed_distance=-signed_distance;
        plane.Translate(gp_Vec(plane.Axis().Direction())*signed_distance);
        result.offset=new Geom_Plane(plane);
    } else if(surface.GetType()==GeomAbs_Cylinder) {
        auto cylinder=surface.Cylinder();
        if(!cylinder.Position().Direct())signed_distance=-signed_distance;
        result.surface=new Geom_CylindricalSurface(cylinder);
        if(std::abs(cylinder.Radius()+signed_distance)<1.e-9) {
            result.collapsed=true;return result;
        }
        if(cylinder.Radius()+signed_distance<=0.)
            throw std::runtime_error("Rolling route offset cylinder collapsed");
        cylinder.SetRadius(cylinder.Radius()+signed_distance);
        result.offset=new Geom_CylindricalSurface(cylinder);
    } else if(surface.GetType()==GeomAbs_Torus) {
        auto torus=surface.Torus();result.surface=new Geom_ToroidalSurface(torus);
        if(!torus.Position().Direct())signed_distance=-signed_distance;
        if(torus.MinorRadius()+signed_distance<=1.e-9)throw std::runtime_error("Torus offset collapsed");
        torus.SetMinorRadius(torus.MinorRadius()+signed_distance);
        result.offset=new Geom_ToroidalSurface(torus);
    } else throw std::runtime_error("Rolling route requires analytic supports");
    return result;
}
inline bool same(const Support& a,const Support& b,double tolerance) {
    if(a.face.IsSame(b.face))return true;
    const BRepAdaptor_Surface x(a.face),y(b.face);
    if(x.GetType()!=y.GetType())return false;
    if(x.GetType()==GeomAbs_Plane)
        return x.Plane().Axis().Direction().IsParallel(y.Plane().Axis().Direction(),1.e-9)&&
            x.Plane().Distance(y.Plane().Location())<tolerance;
    if(x.GetType()==GeomAbs_Torus) {
        const auto c=x.Torus(),d=y.Torus();
        return c.Location().Distance(d.Location())<tolerance&&
            std::abs(c.MajorRadius()-d.MajorRadius())<tolerance&&
            std::abs(c.MinorRadius()-d.MinorRadius())<tolerance&&
            c.Axis().Direction().IsParallel(d.Axis().Direction(),1.e-9);
    }
    if(x.GetType()!=GeomAbs_Cylinder)return false;
    const auto c=x.Cylinder(),d=y.Cylinder();
    return std::abs(c.Radius()-d.Radius())<tolerance&&
        c.Axis().Direction().IsParallel(d.Axis().Direction(),1.e-9)&&
        gp_Lin(c.Axis()).Distance(d.Location())<tolerance;
}
inline gp_Pnt joint(const Segment& a,const Segment& b,const gp_Pnt& point,
        double signed_radius,double tolerance) {
    if(a.collapsed)return a.start;
    if(b.collapsed)return b.start;
    const auto guess=center_guess(a,point,signed_radius);
    GeomAPI_ProjectPointOnCurve first_projection(guess,a.centers),second_projection(guess,b.centers);
    if(first_projection.NbPoints()&&second_projection.NbPoints()&&
       first_projection.LowerDistance()<tolerance&&second_projection.LowerDistance()<tolerance)
        return guess;
    for(std::size_t i=0;i<2;++i)for(std::size_t j=0;j<2;++j) {
        if(!same(a.supports[i],b.supports[j],tolerance))continue;
        if(same(a.supports[1-i],b.supports[1-j],tolerance)) {
            return nearest_on_curve(guess,a.centers).second;
        }
        const auto& previous=a.supports[1-i];
        const auto& next=b.supports[1-j];
        const auto& toroidal=BRepAdaptor_Surface(previous.face).GetType()==GeomAbs_Torus?previous:next;
        const auto& planar=BRepAdaptor_Surface(previous.face).GetType()==GeomAbs_Plane?previous:next;
        if(BRepAdaptor_Surface(toroidal.face).GetType()==GeomAbs_Torus&&
           BRepAdaptor_Surface(planar.face).GetType()==GeomAbs_Plane) {
            const auto torus=occ::down_cast<Geom_ToroidalSurface>(toroidal.offset)->Torus();
            const auto n=normal(planar.face,point);
            const auto seam=torus.Location().Translated(gp_Vec(n)*torus.MinorRadius());
            occ::handle<Geom_Circle> circle=new Geom_Circle(gp_Ax2(seam,torus.Axis().Direction()),torus.MajorRadius());
            GeomAPI_IntCS intersection(circle,a.supports[i].offset);
            double distance=1.e100;gp_Pnt best;
            for(int k=1;intersection.IsDone()&&k<=intersection.NbPoints();++k)
                if(intersection.Point(k).Distance(guess)<distance){best=intersection.Point(k);distance=best.Distance(guess);}
            if(distance<1.e100)return best;
        }
        const auto& round=BRepAdaptor_Surface(previous.face).GetType()==GeomAbs_Cylinder
            ?previous:next;
        if(BRepAdaptor_Surface(round.face).GetType()!=GeomAbs_Cylinder)continue;
        const auto cylinder=BRepAdaptor_Surface(round.face).Cylinder();
        const gp_Pnt seam=point.Translated(gp_Vec(normal(round.face,point))*signed_radius);
        occ::handle<Geom_Line> line=new Geom_Line(seam,cylinder.Axis().Direction());
        GeomAPI_IntCS intersection(line,a.supports[i].offset);
        if(!intersection.IsDone())continue;
        double distance=std::numeric_limits<double>::infinity();gp_Pnt best;
        for(int k=1;k<=intersection.NbPoints();++k)
            if(intersection.Point(k).Distance(guess)<distance) {
                best=intersection.Point(k);distance=best.Distance(guess);
            }
        if(std::isfinite(distance))return best;
    }
    throw std::runtime_error("Rolling route has no common support at a transition");
}
inline TopoDS_Shape boolean(const TopoDS_Shape& shape,const TopoDS_Shape& tool,
        bool cut,double tolerance) {
    BRepAlgoAPI_BooleanOperation operation;
    operation.SetOperation(cut?BOPAlgo_CUT:BOPAlgo_COMMON);
    operation.SetArguments({shape});operation.SetTools({tool});
    operation.SetNonDestructive(true);operation.SetFuzzyValue(tolerance);
    operation.Build();
    if(!operation.IsDone()||operation.Shape().IsNull()||
       !BRepCheck_Analyzer(operation.Shape()).IsValid())
        throw std::runtime_error("Rolling route support trim failed");
    return operation.Shape();
}
inline TopoDS_Shape clip(const TopoDS_Shape& shape,
        const occ::handle<Geom_Surface>& surface,const gp_Pnt& inside,double tolerance) {
    if(const auto torus=occ::down_cast<Geom_ToroidalSurface>(surface)) {
        const auto t=torus->Torus();
        auto solid=BRepPrimAPI_MakeTorus(gp_Ax2(t.Location(),t.Axis().Direction(),t.Position().XDirection()),t.MajorRadius(),t.MinorRadius()).Solid();
        BRepClass3d_SolidClassifier classifier(solid,inside,tolerance);
        return boolean(shape,solid,classifier.State()!=TopAbs_IN,tolerance);
    }
    if(const auto cylinder=occ::down_cast<Geom_CylindricalSurface>(surface)) {
        Bnd_Box bounds;BRepBndLib::Add(shape,bounds);
        double x0,y0,z0,x1,y1,z1;bounds.Get(x0,y0,z0,x1,y1,z1);
        const auto geometry=cylinder->Cylinder();
        const gp_Vec axis(geometry.Axis().Direction());
        double lo=1.e100,hi=-1.e100;
        for(double x:{x0,x1})for(double y:{y0,y1})for(double z:{z0,z1}) {
            double t=gp_Vec(geometry.Location(),gp_Pnt(x,y,z)).Dot(axis);
            lo=std::min(lo,t);hi=std::max(hi,t);
        }
        const gp_Ax2 frame(geometry.Location().Translated(axis*(lo-1.)),
            geometry.Axis().Direction(),geometry.Position().XDirection());
        auto region=BRepPrimAPI_MakeCylinder(frame,geometry.Radius(),hi-lo+2.).Solid();
        return boolean(shape,region,gp_Lin(geometry.Axis()).Distance(inside)>geometry.Radius(),tolerance);
    }
    auto face=BRepBuilderAPI_MakeFace(surface,tolerance).Face();
    return boolean(shape,BRepPrimAPI_MakeHalfSpace(face,inside).Solid(),false,tolerance);
}
inline gp_Pnt section_corner(const Segment& item,const gp_Pnt& center,
        const gp_Dir& axis,gp_Pnt point,double tolerance) {
    if(normal(item.supports[0].face,center).Dot(normal(item.supports[1].face,center))>1.-1.e-12) {
        GeomAPI_ProjectPointOnSurf projection(center,item.supports[0].surface);
        if(projection.NbPoints())return projection.NearestPoint();
    }
    for(int iteration=0;iteration<32;++iteration) {
        std::array<gp_Vec,3> normals;std::array<double,3> errors;
        for(std::size_t i=0;i<2;++i) {
            BRepAdaptor_Surface surface(item.supports[i].face);
            if(surface.GetType()==GeomAbs_Plane) {
                normals[i]=gp_Vec(surface.Plane().Axis().Direction());
                errors[i]=gp_Vec(surface.Plane().Location(),point).Dot(normals[i]);
            } else if(surface.GetType()==GeomAbs_Torus) {
                auto torus=surface.Torus();const gp_Vec a(torus.Axis().Direction());
                auto radial=gp_Vec(torus.Location(),point);radial-=a*radial.Dot(a);
                const auto spine=torus.Location().Translated(radial.Normalized()*torus.MajorRadius());
                const auto minor=gp_Vec(spine,point);
                errors[i]=minor.Magnitude()-torus.MinorRadius();normals[i]=minor.Normalized();
            } else {
                auto cylinder=surface.Cylinder();const gp_Vec a(cylinder.Axis().Direction());
                auto radial=gp_Vec(cylinder.Location(),point);radial-=a*radial.Dot(a);
                errors[i]=radial.Magnitude()-cylinder.Radius();normals[i]=radial.Normalized();
            }
        }
        normals[2]=gp_Vec(axis);errors[2]=gp_Vec(center,point).Dot(normals[2]);
        if(std::max({std::abs(errors[0]),std::abs(errors[1]),std::abs(errors[2])})<tolerance)return point;
        const double determinant=normals[0].Dot(normals[1].Crossed(normals[2]));
        if(std::abs(determinant)<1.e-12)break;
        const auto step=(normals[1].Crossed(normals[2])*errors[0]+normals[2].Crossed(normals[0])*errors[1]+normals[0].Crossed(normals[1])*errors[2])/determinant;
        point.Translate(-step);
    }
    throw std::runtime_error("Source section corner did not converge");
}
inline void refine_parallel_torus_centers(Segment& item,double tolerance) {
    // In a plane normal to the parallel axes, the center is the intersection
    // of two circles. Parameterize by the torus minor angle, preserving the
    // one-sided tangent where those circles touch at the end of the route.
    int torus_index=-1,cylinder_index=-1;
    for(int i=0;i<2;++i){if(BRepAdaptor_Surface(item.supports[i].face).GetType()==GeomAbs_Torus)torus_index=i;if(BRepAdaptor_Surface(item.supports[i].face).GetType()==GeomAbs_Cylinder)cylinder_index=i;}
    if(torus_index<0||cylinder_index<0)return;
    const auto torus=occ::down_cast<Geom_ToroidalSurface>(item.supports[torus_index].offset)->Torus();
    const auto cylinder=occ::down_cast<Geom_CylindricalSurface>(item.supports[cylinder_index].offset)->Cylinder();
    if(!torus.Axis().Direction().IsParallel(cylinder.Axis().Direction(),1.e-10))return;
    const gp_Vec axis(torus.Axis().Direction());auto baseline=gp_Vec(torus.Location(),cylinder.Location());baseline-=axis*baseline.Dot(axis);
    const double distance=baseline.Magnitude();if(distance<tolerance)return;
    const auto x=baseline.Normalized(),y=axis.Crossed(x);
    const auto parameter=[&](const gp_Pnt& p){const auto d=gp_Vec(torus.Location(),p);const double z=d.Dot(axis),rho=(d-axis*z).Magnitude();return std::atan2(z,rho-torus.MajorRadius());};
    double a=parameter(item.start),b=parameter(item.end);b+=2.*std::numbers::pi*std::round((a-b)/(2.*std::numbers::pi));
    double gap=torus.MajorRadius()-torus.MinorRadius()+cylinder.Radius()-distance;
    // A solved tangent Sketch can leave a sub-nanometre residual between
    // the supporting circles. Treat it within the center fit's accuracy,
    // rather than fitting the resulting square-root cusp with thousands of
    // stations. Keep the original support surfaces for contact validation.
    constexpr double fit_tolerance=1.e-9;
    const double tangent_residual=std::max(fit_tolerance*.1,
        64.*std::numeric_limits<double>::epsilon()*(distance+torus.MajorRadius()+torus.MinorRadius()+cylinder.Radius()));
    if(std::abs(gap)<tangent_residual) {
        gap=0.;
        for(auto* t:{&a,&b})if(std::abs(std::abs(*t)-std::numbers::pi)<1.e-5)*t=std::copysign(std::numbers::pi,*t);
    }
    const bool backwards=b<a;if(backwards)std::swap(a,b);
    const double branch=gp_Vec(torus.Location(),item.start).Dot(y)+gp_Vec(torus.Location(),item.end).Dot(y)<0.?-1.:1.;

    const auto sample=[&](double t){
        const double r=torus.MajorRadius()+torus.MinorRadius()*std::cos(t),dr=-torus.MinorRadius()*std::sin(t),d2r=-torus.MinorRadius()*std::cos(t);
        const double along=(r*r-cylinder.Radius()*cylinder.Radius()+distance*distance)/(2.*distance),da=r*dr/distance,d2a=(dr*dr+r*d2r)/distance;
        const double cosine=std::cos(t*.5),sum_delta=gap+2.*torus.MinorRadius()*cosine*cosine;
        // Factored circle-intersection height avoids subtracting nearly equal
        // squared lengths at the collapsed end.
        const double h2=sum_delta*(r+cylinder.Radius()+distance)*(distance-r+cylinder.Radius())*(distance+r-cylinder.Radius())/(4.*distance*distance);
        if(h2<-1.e-8)throw std::runtime_error("Analytic center branch does not exist");
        const double h=std::sqrt(std::max(0.,h2));
        double dh=0.;
        if(h>1.e-5)dh=(r*dr-along*da)/h;
        else {const double second=2.*(dr*dr+r*d2r-da*da-along*d2a);dh=(t<.5*(a+b)?1.:-1.)*std::sqrt(std::max(0.,second*.5));}
        const auto p=torus.Location().Translated(x*along+y*(branch*h)+axis*(torus.MinorRadius()*std::sin(t)));
        const auto derivative=x*da+y*(branch*dh)+axis*(torus.MinorRadius()*std::cos(t));
        return std::pair{p,derivative};
    };
    for(int count=17;count<=2049;count=2*count-1) {
        occ::handle<NCollection_HArray1<gp_Pnt>> points=new NCollection_HArray1<gp_Pnt>(1,count);
        occ::handle<NCollection_HArray1<double>> parameters=new NCollection_HArray1<double>(1,count);
        for(int i=0;i<count;++i){const double t=a+(b-a)*i/(count-1);points->SetValue(i+1,sample(t).first);parameters->SetValue(i+1,t);}
        GeomAPI_PointsToBSpline fit(points->Array1(),parameters->Array1(),5,10,GeomAbs_C3,1.e-11);
        if(!fit.IsDone())throw std::runtime_error("Analytic center interpolation failed");
        const auto curve=fit.Curve();
        for(bool end:{false,true}) {
            const int last=curve->NbPoles(),pole=end?last:1,control=end?last-1:2;
            const double parameter=end?b:a;
            const double span=end?curve->Knot(curve->NbKnots())-curve->Knot(curve->NbKnots()-1):curve->Knot(2)-curve->Knot(1);
            curve->SetPole(pole,sample(parameter).first);
            curve->SetPole(control,sample(parameter).first.Translated(sample(parameter).second*(span/curve->Degree()*(end?-1.:1.))));
        }
        double error=0.;
        for(int i=0;i<count-1;++i)for(double f:{.2,.4,.6,.8}) {
            const double t=a+(b-a)*(i+f)/(count-1);const auto p=curve->Value(t);
            const auto d=gp_Vec(torus.Location(),p);const double z=d.Dot(axis);
            const double rho=(d-axis*z).Magnitude();
            error=std::max({error,p.Distance(sample(t).first),
                std::abs(std::hypot(rho-torus.MajorRadius(),z)-torus.MinorRadius()),
                std::abs(gp_Lin(cylinder.Axis()).Distance(p)-cylinder.Radius())});
        }
        if(std::getenv("ZIMA_CPP_FILLET_END_TRACE"))
            std::fprintf(stderr,"Rolling center fit: stations=%d error=%.15g\n",count,error);
        if(error<fit_tolerance){item.centers=curve;item.start=sample(backwards?b:a).first;item.end=sample(backwards?a:b).first;return;}
    }
    if(std::getenv("ZIMA_CPP_FILLET_END_TRACE"))
        std::fprintf(stderr,"Rolling center fit failed: major=%.15g minor=%.15g cylinder=%.15g d=%.15g gap=%.15g range=%.15g %.15g\n",torus.MajorRadius(),torus.MinorRadius(),cylinder.Radius(),distance,gap,a,b);
    throw std::runtime_error("Analytic center interpolation did not converge");
}
inline Result build(std::span<const TopoDS_Edge> ordered,
        std::span<const std::array<TopoDS_Face,2>> faces,
        double radius,bool adds,double tolerance,bool component_tools=false) {
    // Contact construction needs a tighter tolerance than the document's
    // Boolean merge allowance; the latter may be one micron or larger.
    tolerance=std::min(tolerance,1.e-7);
    const bool torus_route=std::ranges::any_of(faces,[](const auto& pair) {
        return std::ranges::any_of(pair,[](const auto& face) {
            return BRepAdaptor_Surface(face).GetType()==GeomAbs_Torus;
        });
    });
    std::vector<TopoDS_Edge> merged;std::vector<std::array<TopoDS_Face,2>> merged_faces;std::vector<bool> merged_source;
    for(std::size_t i=0;i<ordered.size();++i) {
        bool torus=false;for(const auto& f:faces[i])torus=torus||BRepAdaptor_Surface(f).GetType()==GeomAbs_Torus;
        const auto equal=[&](const TopoDS_Face& a,const TopoDS_Face& b){Support x,y;x.face=a;y.face=b;return same(x,y,tolerance);};
        if(torus&&!merged.empty()&&((equal(faces[i][0],merged_faces.back()[0])&&equal(faces[i][1],merged_faces.back()[1]))||(equal(faces[i][1],merged_faces.back()[0])&&equal(faces[i][0],merged_faces.back()[1])))) {
            const auto curve=[](const TopoDS_Edge& e)->occ::handle<Geom_Curve>{double a,b;auto c=BRep_Tool::Curve(e,a,b);occ::handle<Geom_Curve> trimmed=new Geom_TrimmedCurve(c,a,b);if(e.Orientation()==TopAbs_REVERSED)trimmed->Reverse();return trimmed;};
            merged.back()=BRepBuilderAPI_MakeEdge(joined(curve(merged.back()),curve(ordered[i]),tolerance)).Edge();
            merged_source.back()=true;
        } else {merged.push_back(ordered[i]);merged_faces.push_back(faces[i]);merged_source.push_back(false);}
    }
    ordered=merged;faces=merged_faces;
    TopoDS_Vertex route_first,route_last,route_ignored;
    TopExp::Vertices(ordered.front(),route_first,route_ignored,true);
    TopExp::Vertices(ordered.back(),route_ignored,route_last,true);
    // A perpendicular center section need not meet the authored support seam:
    // at a plane/cylinder join it can extend the cylinder past its trimmed end.
    // Close the route with bands following the real source vertices at joins;
    // keep the normal sections only at genuinely open terminals.
    const bool route_closed=route_first.IsSame(route_last);
    std::vector<TopoDS_Face> route_bands,route_envelopes;
    const double signed_radius=adds?radius:-radius;
    std::vector<Segment> segments;
    for(std::size_t i=0;i<ordered.size();++i) {
        Segment item;item.source=ordered[i];
        item.supports={support(faces[i][0],signed_radius),support(faces[i][1],signed_radius)};
        BRepAdaptor_Curve guide(item.source);
        auto middle=guide.Value(.5*(guide.FirstParameter()+guide.LastParameter()));
        const auto guess=center_guess(item,middle,signed_radius);
        if(item.supports[0].collapsed||item.supports[1].collapsed) {
            const auto index=item.supports[0].collapsed?0:1;
            const auto cylinder=BRepAdaptor_Surface(item.supports[index].face).Cylinder();
            if(item.supports[1-index].collapsed)throw std::runtime_error("Both rolling supports collapsed");
            GeomAPI_IntCS intersection(new Geom_Line(cylinder.Axis()),item.supports[1-index].offset);
            if(!intersection.IsDone()||intersection.NbPoints()!=1)throw std::runtime_error("Collapsed rolling support has no unique center");
            item.start=item.end=intersection.Point(1);item.collapsed=true;
            segments.push_back(std::move(item));continue;
        }
        GeomAPI_IntSS intersection(item.supports[0].offset,item.supports[1].offset,std::min(tolerance,1.e-10));
        if(!intersection.IsDone())throw std::runtime_error("Rolling route offset intersection failed");
        double nearest=1.e100;int chosen=0;
        for(int k=1;k<=intersection.NbLines();++k) {
            GeomAPI_ProjectPointOnCurve projection(guess,intersection.Line(k));

            if(projection.NbPoints()&&projection.LowerDistance()<nearest) {
                nearest=projection.LowerDistance();item.centers=intersection.Line(k);chosen=k;
            }
        }
        if(item.centers.IsNull())throw std::runtime_error("Rolling route has no center line");
        if(merged_source[i]) {
            TopoDS_Vertex a,b;TopExp::Vertices(item.source,a,b,true);
            std::array<gp_Pnt,2> required;
            for(int end=0;end<2;++end) {
                const auto guess=center_guess(item,BRep_Tool::Pnt(end?b:a),signed_radius);
                double best=1.e100;
                for(int k=1;k<=intersection.NbLines();++k) {
                    const auto candidate=nearest_on_curve(guess,intersection.Line(k)).second;
                    if(candidate.Distance(guess)<best){best=candidate.Distance(guess);required[end]=candidate;}
                }
            }
            item.centers=connected_intersection(intersection,chosen,tolerance,&required);
        }
        // IntSS may return a closed, non-periodic spline. A route crossing its
        // seam must keep the short authored branch instead of the other turn.
        if(item.centers->IsClosed()&&!item.centers->IsPeriodic())
            if(const auto spline=occ::down_cast<Geom_BSplineCurve>(item.centers))spline->SetPeriodic();
        TopoDS_Vertex a,b;TopExp::Vertices(item.source,a,b,true);
        if(!torus_route) {
            GeomAPI_ProjectPointOnCurve start(center_guess(item,BRep_Tool::Pnt(a),signed_radius),item.centers);
            GeomAPI_ProjectPointOnCurve end(center_guess(item,BRep_Tool::Pnt(b),signed_radius),item.centers);
            if(!start.NbPoints()||!end.NbPoints())throw std::runtime_error("Rolling route endpoint projection failed");
            item.start=start.NearestPoint();item.end=end.NearestPoint();
        } else {
        item.start=nearest_on_curve(center_guess(item,BRep_Tool::Pnt(a),signed_radius),item.centers).second;
        item.end=nearest_on_curve(center_guess(item,BRep_Tool::Pnt(b),signed_radius),item.centers).second;
        for(auto* endpoint:{&item.start,&item.end})
            if(normal(item.supports[0].face,*endpoint).Dot(normal(item.supports[1].face,*endpoint))>1.-1.e-12)
                for(double t:{item.centers->FirstParameter(),item.centers->LastParameter()})
                    if(endpoint->Distance(item.centers->Value(t))<20.*tolerance)*endpoint=item.centers->Value(t);
        }
        segments.push_back(std::move(item));
    }
    for(std::size_t i=1;i<segments.size();++i) {
        TopoDS_Vertex a,b;TopExp::Vertices(ordered[i],a,b,true);
        const auto center=joint(segments[i-1],segments[i],BRep_Tool::Pnt(a),signed_radius,tolerance);
        segments[i-1].end=center;segments[i].start=center;
    }
    if(segments.size()>1) {
        TopoDS_Vertex first,last,ignored;
        TopExp::Vertices(ordered.front(),first,ignored,true);
        TopExp::Vertices(ordered.back(),ignored,last,true);
        if(first.IsSame(last)) {
            const auto center=joint(segments.back(),segments.front(),BRep_Tool::Pnt(first),signed_radius,tolerance);
            segments.back().end=center;segments.front().start=center;
        }
    }
    const auto common_support=std::ranges::find_if(segments.front().supports,[&](const auto& candidate) {
        const auto type=BRepAdaptor_Surface(candidate.face).GetType();
        if(type!=GeomAbs_Plane&&type!=GeomAbs_Cylinder)return false;
        return std::ranges::all_of(segments,[&](const auto& segment) {
            return std::ranges::any_of(segment.supports,[&](const auto& other) {
                return same(candidate,other,tolerance)&&
                    normal(candidate.face,segment.start).Dot(normal(other.face,segment.start))>1.-1.e-9;
            });
        });
    });
    const bool joined_bands=common_support!=segments.front().supports.end()&&!torus_route&&!component_tools&&segments.size()>1&&
        std::ranges::none_of(segments,[](const auto& segment){return segment.collapsed;});
    Result result;
    for(auto& item:segments) {
        if(!item.collapsed)refine_parallel_torus_centers(item,tolerance);
        if(item.collapsed) {
            const std::size_t index=&item-segments.data();
            if(index==0||index+1==segments.size())throw std::runtime_error("Collapsed rolling support needs adjacent sections");
            const auto center=item.start;
            gp_Pnt ignored;gp_Vec previous_tangent,next_tangent;
            GeomAPI_ProjectPointOnCurve previous(center,segments[index-1].centers),next(center,segments[index+1].centers);
            segments[index-1].centers->D1(previous.LowerDistanceParameter(),ignored,previous_tangent);
            segments[index+1].centers->D1(next.LowerDistanceParameter(),ignored,next_tangent);
            BRepAdaptor_Curve source(item.source);const auto corner=source.Value(.5*(source.FirstParameter()+source.LastParameter()));
            const auto inside=corner.Translated(gp_Vec(corner,center)*.05);
            TopoDS_Shape cell=BRepPrimAPI_MakeBox(center.Translated(gp_Vec(-4.*radius,-4.*radius,-4.*radius)),8.*radius,8.*radius,8.*radius).Shape();
            cell=clip(cell,new Geom_Plane(center,gp_Dir(previous_tangent)),inside,tolerance);
            cell=clip(cell,new Geom_Plane(center,gp_Dir(next_tangent)),inside,tolerance);
            for(const auto& surface:item.supports)cell=clip(cell,surface.surface,inside,tolerance);
            auto ball=BRepPrimAPI_MakeSphere(center,radius).Shape();
            BRepAlgoAPI_Cut cut;cut.SetArguments({cell});cut.SetTools({ball});cut.SetNonDestructive(true);cut.SetFuzzyValue(tolerance);cut.Build();
            if(!cut.IsDone()||!BRepCheck_Analyzer(cut.Shape()).IsValid())throw std::runtime_error("Collapsed rolling sphere trim failed");
            Result component;
            for(TopExp_Explorer it(cut.Shape(),TopAbs_SOLID);it.More();it.Next()) {
                BRepClass3d_SolidClassifier classifier(it.Current(),inside,tolerance);
                if(classifier.State()==TopAbs_IN){component.solid=it.Current();break;}
            }
            if(component.solid.IsNull())throw std::runtime_error("Collapsed rolling sphere corner missing");
            for(TopExp_Explorer it(component.solid,TopAbs_FACE);it.More();it.Next()) {
                const auto face=TopoDS::Face(it.Current());
                if(BRepAdaptor_Surface(face).GetType()==GeomAbs_Sphere)component.faces.push_back(face);
            }
            if(component.faces.empty())throw std::runtime_error("Collapsed rolling sphere surface missing");
            BRepAlgoAPI_Fuse fuse;fuse.SetArguments({result.solid});fuse.SetTools({component.solid});fuse.SetNonDestructive(true);fuse.SetFuzzyValue(tolerance);fuse.Build();
            if(!fuse.IsDone()||!BRepCheck_Analyzer(fuse.Shape()).IsValid())throw std::runtime_error("Collapsed rolling sphere join failed");
            result.faces.insert(result.faces.end(),component.faces.begin(),component.faces.end());
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> final_faces;TopExp::MapShapes(fuse.Shape(),TopAbs_FACE,final_faces);
            std::vector<TopoDS_Face> mapped;
            for(const auto& face:result.faces) {
                if(final_faces.Contains(face))mapped.push_back(face);
                for(const auto& changed:fuse.Modified(face))if(changed.ShapeType()==TopAbs_FACE&&final_faces.Contains(changed))mapped.push_back(TopoDS::Face(changed));
            }
            result.solid=fuse.Shape();result.faces=std::move(mapped);continue;
        }
        const auto start=nearest_on_curve(item.start,item.centers),end=nearest_on_curve(item.end,item.centers);
        if(start.second.Distance(item.start)>20.*tolerance||end.second.Distance(item.end)>20.*tolerance)
            throw std::runtime_error("Rolling route joint misses its offset supports");
        item.first=start.first;item.last=end.first;
        BRepAdaptor_Curve original(item.source);
        gp_Pnt ignored;gp_Vec direction,guide_direction;
        item.centers->D1(item.first,ignored,direction);
        original.D1(item.source.Orientation()==TopAbs_REVERSED?original.LastParameter():original.FirstParameter(),ignored,guide_direction);
        if(item.source.Orientation()==TopAbs_REVERSED)guide_direction.Reverse();
        const bool increasing=direction.Dot(guide_direction)>0.;
        if(item.centers->IsPeriodic()) {
            if(increasing&&item.last<item.first)item.last+=item.centers->Period();
            if(!increasing&&item.last>item.first)item.last-=item.centers->Period();
        }
        const int pieces=item.centers->IsPeriodic()?std::max(1,int(std::ceil(std::abs(item.last-item.first)/(std::numbers::pi/3.)))):1;
        for(int part=0;part<pieces;++part) {
            double u=item.first+(item.last-item.first)*part/pieces;
            double v=item.first+(item.last-item.first)*(part+1)/pieces;
            const auto first_center=item.centers->Value(u),last_center=item.centers->Value(v);
            if(torus_route&&normal(item.supports[0].face,first_center).Dot(normal(item.supports[1].face,first_center))>
               normal(item.supports[0].face,last_center).Dot(normal(item.supports[1].face,last_center))+1.e-8)std::swap(u,v);

            auto rail=BRepBuilderAPI_MakeEdge(item.centers,std::min(u,v),std::max(u,v)).Edge();
            if(v<u)rail.Reverse();
            gp_Pnt first,last;gp_Vec tangent_first,tangent_last;
            item.centers->D1(u,first,tangent_first);item.centers->D1(v,last,tangent_last);

            if(v<u){tangent_first.Reverse();tangent_last.Reverse();}
            std::optional<gp_Dir> binormal;
            for(const auto& surface:item.supports)
                if(BRepAdaptor_Surface(surface.face).GetType()==GeomAbs_Plane)
                    binormal=normal(surface.face,first);
            gp_Ax2 circle_frame(first,gp_Dir(tangent_first));
            TopoDS_Edge circle;
            TopoDS_Wire section;
            if(binormal) {
                circle_frame.SetXDirection(*binormal);
                std::optional<double> anchor_angle;double lo=1.e100,hi=-1.e100;
                for(int sample=0;sample<=20;++sample) {
                    const double parameter=u+(v-u)*sample/20.;
                    gp_Pnt center;gp_Vec tangent;item.centers->D1(parameter,center,tangent);
                    if(v<u)tangent.Reverse();
                    const gp_Vec y=gp_Vec(gp_Dir(tangent)).Crossed(gp_Vec(*binormal));
                    for(const auto& surface:item.supports) {
                        auto radial=gp_Vec(normal(surface.face,center));
                        if(adds)radial.Reverse();
                        double angle=std::atan2(radial.Dot(y),radial.Dot(gp_Vec(*binormal)));
                        if(anchor_angle)angle+=2.*std::numbers::pi*std::round((*anchor_angle-angle)/(2.*std::numbers::pi));
                        else anchor_angle=angle;
                        lo=std::min(lo,angle);hi=std::max(hi,angle);
                    }
                }
                lo-=.05;hi+=.05;
                circle=BRepBuilderAPI_MakeEdge(gp_Circ(circle_frame,radius),lo,hi).Edge();
                TopoDS_Vertex a,b;TopExp::Vertices(circle,a,b,true);
                BRepBuilderAPI_MakeWire wire;wire.Add(circle);
                wire.Add(BRepBuilderAPI_MakeEdge(BRep_Tool::Pnt(b),first).Edge());
                wire.Add(BRepBuilderAPI_MakeEdge(first,BRep_Tool::Pnt(a)).Edge());
                section=wire.Wire();
            } else {
                GeomFill_Frenet law;law.SetCurve(new GeomAdaptor_Curve(item.centers,std::min(u,v),std::max(u,v)));
                gp_Vec tangent,n,b;law.D0(u,tangent,n,b);

                circle_frame.SetXDirection(gp_Dir(n));
                std::optional<double> anchor_angle;double lo=1.e100,hi=-1.e100;
                for(int sample=0;sample<=20;++sample) {
                    const double parameter=u+(v-u)*sample/20.;
                    law.D0(parameter,tangent,n,b);if(v<u)b.Reverse();
                    const auto center=item.centers->Value(parameter);
                    for(const auto& surface:item.supports) {
                        auto radial=gp_Vec(normal(surface.face,center));if(adds)radial.Reverse();
                        double angle=std::atan2(radial.Dot(b),radial.Dot(n));
                        if(anchor_angle)angle+=2.*std::numbers::pi*std::round((*anchor_angle-angle)/(2.*std::numbers::pi));
                        else anchor_angle=angle;
                        lo=std::min(lo,angle);hi=std::max(hi,angle);
                    }
                }
                lo-=.05;hi+=.05;
                circle=BRepBuilderAPI_MakeEdge(gp_Circ(circle_frame,radius),lo,hi).Edge();
                TopoDS_Vertex a,bv;TopExp::Vertices(circle,a,bv,true);
                BRepBuilderAPI_MakeWire wire;wire.Add(circle);
                wire.Add(BRepBuilderAPI_MakeEdge(BRep_Tool::Pnt(bv),first).Edge());
                wire.Add(BRepBuilderAPI_MakeEdge(first,BRep_Tool::Pnt(a)).Edge());
                section=wire.Wire();
            }
            BRepOffsetAPI_MakePipeShell pipe(BRepBuilderAPI_MakeWire(rail).Wire());
            // The envelope must agree with its analytic contact curves more
            // accurately than the final Boolean merge allowance. Otherwise a
            // tangent join can retain a narrow support flap or an open seam.
            pipe.SetTolerance(std::min(tolerance,1.e-10),std::min(tolerance,1.e-10),1.e-9);
            if(binormal)pipe.SetMode(*binormal);else pipe.SetMode(true);
            TopoDS_Vertex rail_start,rail_end;TopExp::Vertices(rail,rail_start,rail_end,true);
            pipe.Add(section,rail_start,false,false);pipe.Build();
            if(!pipe.IsDone()||!pipe.MakeSolid())throw std::runtime_error("Rolling route tube failed");

            TopoDS_Shape pipe_shape=pipe.Shape();
            std::vector<std::pair<TopoDS_Edge,std::size_t>> contact_edges;
            std::vector<TopoDS_Face> lateral_faces;
            for(const auto& source:pipe.Generated(circle))if(source.ShapeType()==TopAbs_FACE)
                lateral_faces.push_back(TopoDS::Face(source));
            if(lateral_faces.size()!=1)throw std::runtime_error("Rolling route has no unique envelope surface");
            {
                BRepFeat_SplitShape split(pipe_shape);
                for(std::size_t support_index=0;support_index<2;++support_index) {
                    const auto& support=item.supports[support_index];
                    auto contact=GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(item.centers,std::min(u,v),std::max(u,v)));
                    for(int pole=1;pole<=contact->NbPoles();++pole) {
                        auto point=contact->Pole(pole);
                        if(const auto cylinder=occ::down_cast<Geom_CylindricalSurface>(support.surface)) {
                            const auto offset=occ::down_cast<Geom_CylindricalSurface>(support.offset);
                            const auto axis=cylinder->Axis();const gp_Vec direction(axis.Direction());
                            const auto axis_point=axis.Location().Translated(direction*gp_Vec(axis.Location(),point).Dot(direction));
                            point=axis_point.Translated(gp_Vec(axis_point,point)*(cylinder->Radius()/offset->Radius()));
                        } else point.Translate(gp_Vec(normal(support.face,point))*(-signed_radius));
                        contact->SetPole(pole,point);
                    }
                    auto edge=BRepBuilderAPI_MakeEdge(contact).Edge();
                    if(occ::down_cast<Geom_ToroidalSurface>(support.surface)) {
                        auto basis=BRepBuilderAPI_MakeFace(support.surface,tolerance).Face();
                        BRepOffsetAPI_NormalProjection projection(basis);
                        projection.SetParams(1.e-9,1.e-12,GeomAbs_C2,14,100);
                        projection.SetMaxDistance(radius+20.*tolerance);
                        projection.SetLimit(false);projection.Add(rail);projection.Build();
                        if(!projection.IsDone())throw std::runtime_error("Torus contact projection failed");
                        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> projected;
                        TopExp::MapShapes(projection.Shape(),TopAbs_EDGE,projected);
                        if(projected.IsEmpty())throw std::runtime_error("Torus contact missing");
                        GeomAPI_ProjectPointOnSurf initial(first,support.surface);
                        gp_Pnt current=initial.NearestPoint();occ::handle<Geom_Curve> combined;
                        std::set<int> used;
                        for(int piece=0;piece<projected.Extent();++piece) {
                            int selected=0;double best=1.e100;occ::handle<Geom_Curve> selected_curve;
                            for(int k=1;k<=projected.Extent();++k)if(!used.contains(k)) {
                                double a,b;auto curve=BRep_Tool::Curve(TopoDS::Edge(projected.FindKey(k)),a,b);
                                occ::handle<Geom_Curve> trimmed=new Geom_TrimmedCurve(curve,a,b);
                                if(current.Distance(trimmed->Value(b))<current.Distance(trimmed->Value(a)))trimmed->Reverse();
                                const double gap=current.Distance(trimmed->Value(trimmed->FirstParameter()));
                                if(gap<best){best=gap;selected=k;selected_curve=trimmed;}
                            }
                            if(best>10.*tolerance)throw std::runtime_error("Torus contact pieces disconnected");
                            combined=combined.IsNull()?selected_curve:occ::handle<Geom_Curve>(joined(combined,selected_curve,tolerance));
                            current=combined->Value(combined->LastParameter());used.insert(selected);
                        }
                        edge=BRepBuilderAPI_MakeEdge(combined).Edge();
                    }
                    {
                        BRep_Builder builder;double maximum=tolerance;
                        for(TopExp_Explorer vertices(edge,TopAbs_VERTEX);vertices.More();vertices.Next()) {
                            const auto vertex=TopoDS::Vertex(vertices.Current());
                            BRepExtrema_DistShapeShape d0(vertex,pipe.FirstShape()),d1(vertex,pipe.LastShape());
                            const double gap=std::min(d0.Value(),d1.Value());
                            const double vertex_tolerance=std::max(tolerance,2.*gap);
                            builder.UpdateVertex(vertex,vertex_tolerance);maximum=std::max(maximum,vertex_tolerance);
                        }
                        builder.UpdateEdge(edge,maximum);
                    }
                    ShapeFix_Edge fix;fix.FixAddPCurve(edge,lateral_faces.front(),false,tolerance);
                    // SameParameter's sampled fit can miss the maximum on a
                    // swept spline, even for plane/cylinder supports. Preserve
                    // the analytic 3D contact and refine its UV curve by the
                    // measured surface metric before joining support bands.
                    precise_pcurve(edge,lateral_faces.front(),tolerance);
                    split.Add(edge,lateral_faces.front());
                    contact_edges.push_back({edge,support_index});
                }
                split.Build();
                if(!split.IsDone()||!BRepCheck_Analyzer(split.Shape()).IsValid())throw std::runtime_error("Contact split failed");
                std::vector<TopoDS_Face> mapped;
                for(const auto& source:lateral_faces)for(const auto& face:split.Modified(source))
                    if(face.ShapeType()==TopAbs_FACE)mapped.push_back(TopoDS::Face(face));
                if(!mapped.empty())lateral_faces=std::move(mapped);
                pipe_shape=split.Shape();
            }
            double contact_error=0.;
            const int samples=torus_route?200:4;
            for(int sample=0;sample<=samples;++sample) {
                const double fraction=torus_route?double(sample)/samples:.1+.2*sample;
                const auto center=item.centers->Value(u+fraction*(v-u));
                for(const auto& support:item.supports) {
                    GeomAPI_ProjectPointOnSurf contact(center,support.surface);
                    if(!contact.NbPoints())continue;
                    double distance=1.e100;
                    for(const auto& generated:pipe.Generated(circle))if(generated.ShapeType()==TopAbs_FACE) {
                        GeomAPI_ProjectPointOnSurf actual(contact.NearestPoint(),BRep_Tool::Surface(TopoDS::Face(generated)));
                        if(actual.NbPoints())distance=std::min(distance,actual.LowerDistance());
                    }
                    contact_error=std::max(contact_error,distance);
                }
            }

            if(contact_error>20.*tolerance)throw std::runtime_error("Rolling route envelope misses its support contacts");
            const auto middle=item.centers->Value(.5*(u+v));
            double source_first,source_last;
            const auto source_curve=BRep_Tool::Curve(item.source,source_first,source_last);
            const auto source_station=[&](const gp_Pnt& center) {
                GeomAPI_ProjectPointOnCurve projection(center,source_curve,source_first,source_last);
                auto point=source_curve->Value(source_first);
                if(center.Distance(source_curve->Value(source_last))<center.Distance(point))point=source_curve->Value(source_last);
                if(projection.NbPoints()&&projection.LowerDistance()<center.Distance(point))point=projection.NearestPoint();
                return point;
            };
            auto edge_point=source_station(middle);
            gp_Pnt section_center;gp_Vec section_tangent;
            item.centers->D1(.5*(u+v),section_center,section_tangent);
            GeomAPI_IntCS cross_section(source_curve,new Geom_Plane(middle,gp_Dir(section_tangent)));
            double best_distance=1.e100;
            for(int k=1;cross_section.IsDone()&&k<=cross_section.NbPoints();++k)
                if(cross_section.Point(k).Distance(middle)<best_distance) {
                    edge_point=cross_section.Point(k);best_distance=edge_point.Distance(middle);
                }
            if(torus_route)edge_point=section_corner(item,middle,gp_Dir(section_tangent),edge_point,tolerance);
            const auto inside=edge_point.Translated(gp_Vec(edge_point,middle)*.05);
            const bool toroidal=BRepAdaptor_Surface(item.supports[0].face).GetType()==GeomAbs_Torus||BRepAdaptor_Surface(item.supports[1].face).GetType()==GeomAbs_Torus;
            // Regular sections already have exact contact boundaries and
            // select their envelope from pipe_shape below. Do not construct
            // an unused Boolean cell: a tangent trim can fail despite the
            // authored band being valid, particularly on a reversed route.
            const bool exact_boundaries=binormal||toroidal||
                (normal(item.supports[0].face,first).Dot(normal(item.supports[1].face,first))<1.-1.e-12&&
                 normal(item.supports[0].face,last).Dot(normal(item.supports[1].face,last))<1.-1.e-12);
            BRepAlgoAPI_Cut cut;
            if(!exact_boundaries) {
            Bnd_Box bounds;BRepBndLib::Add(rail,bounds);bounds.Enlarge(4.*(radius+middle.Distance(edge_point)));
            double x0,y0,z0,x1,y1,z1;bounds.Get(x0,y0,z0,x1,y1,z1);
            TopoDS_Shape cell=BRepPrimAPI_MakeBox(gp_Pnt(x0,y0,z0),gp_Pnt(x1,y1,z1)).Shape();
            cell=clip(cell,new Geom_Plane(first,gp_Dir(tangent_first)),middle,tolerance);
            cell=clip(cell,new Geom_Plane(last,gp_Dir(tangent_last)),middle,tolerance);
            for(const auto& support:item.supports) {
                cell=clip(cell,support.surface,inside,tolerance);
            }
            {
                BRepFeat_SplitShape split(cell);std::size_t count=0;
                for(const auto& [edge,index]:contact_edges) {
                    BRepAdaptor_Curve curve(edge);const auto point=curve.Value(.5*(curve.FirstParameter()+curve.LastParameter()));
                    for(TopExp_Explorer faces(cell,TopAbs_FACE);faces.More();faces.Next()) {
                        const auto face=TopoDS::Face(faces.Current());
                        Support other;other.face=face;
                        if(!same(item.supports[index],other,tolerance))continue;
                        BRepClass_FaceClassifier classifier(face,point,tolerance);
                        if(classifier.State()!=TopAbs_IN&&classifier.State()!=TopAbs_ON)continue;
                        ShapeFix_Edge fix;fix.FixAddPCurve(edge,face,false,tolerance);
                        split.Add(edge,face);++count;
                    }
                }
                if(count) {
                    split.Build();
                    if(!split.IsDone()||!BRepCheck_Analyzer(split.Shape()).IsValid())throw std::runtime_error("Cell contact split failed");
                    cell=split.Shape();
                }
            }
            cut.SetArguments({cell});cut.SetTools({pipe_shape});
            cut.SetNonDestructive(true);cut.SetFuzzyValue(tolerance);cut.Build();
            if(!cut.IsDone()||!BRepCheck_Analyzer(cut.Shape()).IsValid())
                throw std::runtime_error("Rolling route cutter failed");
            }
            Result component;if(!exact_boundaries)component.solid=cut.Shape();
            {
                NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> selected;
                // Trim regular sections from the exact contact boundaries.
                // Boolean intersection at tangent surfaces can leave two
                // nearby seams and a flap even when each face is valid. Keep
                // the established limiting construction at a collapsed end.
                std::array<std::array<TopoDS_Edge,2>,2> cap_edges;
                std::array<std::array<gp_Pnt,2>,2> cap_contacts;
                if(exact_boundaries) {
                    const auto between=[&](occ::handle<Geom_Curve> curve,const gp_Pnt& a,const gp_Pnt& b) {
                        if(curve->IsClosed()&&!curve->IsPeriodic())
                            if(const auto spline=occ::down_cast<Geom_BSplineCurve>(curve->Copy())) {
                                spline->SetPeriodic();curve=spline;
                            }
                        const auto pa=nearest_on_curve(a,curve),pb=nearest_on_curve(b,curve);
                        if(pa.second.Distance(a)>10.*tolerance||pb.second.Distance(b)>10.*tolerance) {

                            throw std::runtime_error("Contact boundary misses section");
                        }
                        double u=pa.first,v=pb.first;

                        if(curve->IsPeriodic())v+=curve->Period()*std::round((u-v)/curve->Period());
                        auto edge=BRepBuilderAPI_MakeEdge(curve,std::min(u,v),std::max(u,v)).Edge();
                        if(v<u)edge.Reverse();
                        // Keep the measured projection residual on each end
                        // vertex so wire assembly can join these exact curves.
                        // The projection was already bounded by 10*tolerance.
                        TopoDS_Vertex start,end;TopExp::Vertices(edge,start,end,true);
                        BRep_Builder builder;
                        builder.UpdateVertex(start,std::max(tolerance,2.*BRep_Tool::Pnt(start).Distance(a)));
                        builder.UpdateVertex(end,std::max(tolerance,2.*BRep_Tool::Pnt(end).Distance(b)));
                        return edge;
                    };
                    // A normal section of two cylinders can intersect both
                    // ends of the same semicircular route. Seed each solve
                    // from its own authored station; the shared middle seed
                    // can converge to the opposite end and cross the cap wire.
                    const auto corner_first=section_corner(item,first,gp_Dir(tangent_first),source_station(first),tolerance);
                    const auto corner_last=section_corner(item,last,gp_Dir(tangent_last),source_station(last),tolerance);
                    TopoDS_Edge source_edge;
                    try {source_edge=between(source_curve,corner_first,corner_last);}
                    catch(const std::runtime_error&) {
                        // A source Boolean edge can be less accurate than the
                        // analytic supports. Reconstruct their intersection
                        // without enlarging the construction tolerance.
                        Segment source_segment=item;
                        source_segment.start=corner_first;source_segment.end=corner_last;
                        for(auto& support:source_segment.supports)support.offset=support.surface;
                        refine_parallel_torus_centers(source_segment,tolerance);
                        if(source_segment.centers!=item.centers)source_edge=between(source_segment.centers,corner_first,corner_last);
                        GeomAPI_IntSS intersection(item.supports[0].surface,item.supports[1].surface,1.e-10);
                        const std::array required{corner_first,corner_last};
                        for(int k=1;source_edge.IsNull()&&intersection.IsDone()&&k<=intersection.NbLines();++k) {
                            try {source_edge=between(connected_intersection(intersection,k,tolerance,&required),corner_first,corner_last);break;}catch(const std::runtime_error&){}
                        }
                        if(source_edge.IsNull())throw;
                    }
                    for(std::size_t index=0;index<2;++index) {
                        const auto& support=item.supports[index];const auto& contact=contact_edges[index].first;
                        double ca,cb;const auto cc=BRep_Tool::Curve(contact,ca,cb);
                        auto a=cc->Value(ca),b=cc->Value(cb);
                        if(a.Distance(first)>b.Distance(first))std::swap(a,b);
                        const auto boundary=[&](const gp_Pnt& center,const gp_Vec& tangent,const gp_Pnt& from,const gp_Pnt& to) {
                            if(from.Distance(to)<=tolerance)return TopoDS_Edge{};
                            if(from.Distance(to)<10.*tolerance&&normal(item.supports[0].face,center).Dot(normal(item.supports[1].face,center))>1.-1.e-12)return TopoDS_Edge{};
                            GeomAPI_IntSS intersection(support.surface,new Geom_Plane(center,gp_Dir(tangent)),tolerance);
                            for(int k=1;intersection.IsDone()&&k<=intersection.NbLines();++k) {
                                try{return between(intersection.Line(k),from,to);}catch(const std::runtime_error&){}
                            }
                            throw std::runtime_error("Contact section has no boundary");
                        };
                        BRepBuilderAPI_MakeWire wire;wire.Add(source_edge);
                        const auto last_edge=boundary(last,tangent_last,corner_last,b);
                        if(!last_edge.IsNull())wire.Add(last_edge);
                        wire.Add(contact);
                        const auto first_edge=boundary(first,tangent_first,a,corner_first);

                        if(!first_edge.IsNull())wire.Add(first_edge);
                        cap_edges[0][index]=first_edge;cap_edges[1][index]=last_edge;
                        cap_contacts[0][index]=a;cap_contacts[1][index]=b;
                        if(!wire.IsDone())throw std::runtime_error("Contact boundary is not connected");
                        BRepBuilderAPI_MakeFace patch(support.surface,wire.Wire(),true);

                        if(!patch.IsDone())throw std::runtime_error("Contact support patch failed");
                        for(TopExp_Explorer e(patch.Face(),TopAbs_EDGE);e.More();e.Next()) {
                            ShapeFix_Edge fix;fix.FixAddPCurve(TopoDS::Edge(e.Current()),patch.Face(),false,tolerance);
                        }
                        ShapeFix_Face fix(patch.Face());fix.SetPrecision(tolerance);fix.SetMaxTolerance(10.*tolerance);fix.Perform();

                        const auto fixed=fix.Face();
                        // Re-evaluate the inside after periodic pcurves have
                        // been aligned; doing it before that can invert a patch.
                        BRepBuilderAPI_MakeFace oriented(support.surface,BRepTools::OuterWire(fixed),true);
                        selected.Add(oriented.Face());
                        if(joined_bands) {
                            TopoDS_Vertex source_a,source_b;TopExp::Vertices(item.source,source_a,source_b,true);
                            const bool first_join=part==0&&(route_closed||&item!=&segments.front());
                            const bool last_join=part+1==pieces&&(route_closed||&item!=&segments.back());
                            const auto band_a=first_join?BRep_Tool::Pnt(source_a):corner_first;
                            const auto band_b=last_join?BRep_Tool::Pnt(source_b):corner_last;
                            const auto connector=[&](const gp_Pnt& from,const gp_Pnt& to,
                                    bool terminal,const gp_Pnt& center,const gp_Vec& tangent) {
                                if(from.Distance(to)<=tolerance)return TopoDS_Edge{};
                                if(!terminal)return boundary(center,tangent,from,to);
                                const BRepAdaptor_Surface surface(support.face);
                                if(surface.GetType()==GeomAbs_Plane ||
                                        (surface.GetType()==GeomAbs_Cylinder&&
                                         gp_Dir(gp_Vec(from,to)).IsParallel(surface.Cylinder().Axis().Direction(),1.e-9)))
                                    return BRepBuilderAPI_MakeEdge(from,to).Edge();
                                if(surface.GetType()==GeomAbs_Cylinder&&same(support,*common_support,tolerance)) {
                                    // Adjacent normal sections overlap at a curved
                                    // support and can leave detached corner slivers.
                                    // Join both bands at the authored source vertex.
                                    // This exact cylinder/plane section is shared
                                    // by both bands, independent of route direction.
                                    const auto midpoint=from.Translated(gp_Vec(from,to)*.5);
                                    const auto section_normal=gp_Vec(from,to).Crossed(gp_Vec(normal(support.face,midpoint)));
                                    return boundary(midpoint,section_normal,from,to);
                                }
                                for(TopExp_Explorer it(support.face,TopAbs_EDGE);it.More();it.Next()) {
                                    double lo,hi;auto curve=BRep_Tool::Curve(TopoDS::Edge(it.Current()),lo,hi);
                                    if(curve.IsNull())continue;
                                    try{return between(curve,from,to);}catch(const std::runtime_error&){}
                                }
                                throw std::runtime_error("Contact support seam is unavailable");
                            };
                            BRepBuilderAPI_MakeWire band;
                            band.Add(between(source_curve,band_a,band_b));
                            const auto end_connector=connector(band_b,b,last_join,last,tangent_last);
                            if(!end_connector.IsNull())band.Add(end_connector);
                            band.Add(contact);
                            const auto start_connector=connector(a,band_a,first_join,first,tangent_first);
                            if(!start_connector.IsNull())band.Add(start_connector);
                            if(!band.IsDone())throw std::runtime_error("Contact support band is disconnected");
                            BRepBuilderAPI_MakeFace make_band(support.surface,band.Wire(),true);
                            if(!make_band.IsDone())throw std::runtime_error("Contact support band failed");
                            for(TopExp_Explorer it(make_band.Face(),TopAbs_EDGE);it.More();it.Next()) {
                                ShapeFix_Edge edge_fix;edge_fix.FixAddPCurve(TopoDS::Edge(it.Current()),make_band.Face(),false,tolerance);
                            }
                            ShapeFix_Face band_fix(make_band.Face());band_fix.SetPrecision(tolerance);
                            band_fix.SetMaxTolerance(10.*tolerance);band_fix.Perform();
                            route_bands.push_back(BRepBuilderAPI_MakeFace(support.surface,BRepTools::OuterWire(band_fix.Face()),true).Face());
                        }
                    }
                }
                const auto select_at=[&](const TopoDS_Shape& shape,const gp_Pnt& point,const auto& accepts) {
                    for(TopExp_Explorer entry(shape,TopAbs_FACE);entry.More();entry.Next()) {
                        const auto face=TopoDS::Face(entry.Current());if(!accepts(face))continue;
                        const auto surface=BRep_Tool::Surface(face);
                        GeomAPI_ProjectPointOnSurf projection(point,surface);
                        if(!projection.NbPoints()||projection.LowerDistance()>10.*tolerance)continue;
                        double u,v;projection.LowerDistanceParameters(u,v);
                        double u0,u1,v0,v1;BRepTools::UVBounds(face,u0,u1,v0,v1);
                        if(surface->IsUPeriodic())u+=surface->UPeriod()*std::round((.5*(u0+u1)-u)/surface->UPeriod());
                        if(surface->IsVPeriodic())v+=surface->VPeriod()*std::round((.5*(v0+v1)-v)/surface->VPeriod());
                        BRepClass_FaceClassifier classifier(face,gp_Pnt2d(u,v),10.*tolerance);
                        if(classifier.State()==TopAbs_IN||classifier.State()==TopAbs_ON)selected.Add(face);
                    }
                };
                if(!exact_boundaries)for(const auto& surface:item.supports) {
                    GeomAPI_ProjectPointOnSurf projection(inside,surface.surface);
                    select_at(cut.Shape(),projection.NearestPoint(),[&](const TopoDS_Face& face){Support other;other.face=face;return same(surface,other,tolerance);});
                }
                const int support_count=selected.Extent();
                const auto rim=middle.Translated(gp_Vec(edge_point,middle).Normalized()*(-radius));
                if(toroidal) {
                    BRepBuilderAPI_MakeWire wire;
                    wire.Add(contact_edges[0].first);
                    for(int end=1;end>=0;--end) {
                        const auto& a=cap_contacts[end][0];const auto& b=cap_contacts[end][1];
                        const auto center=end?last:first;
                        if(a.Distance(b)>10.*tolerance) {
                            const auto midpoint=center.Translated((gp_Vec(center,a)+gp_Vec(center,b)).Normalized()*radius);
                            wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(a,midpoint,b).Value()).Edge());
                        }
                        if(end==1)wire.Add(contact_edges[1].first);
                    }
                    if(!wire.IsDone())throw std::runtime_error("Envelope wire is not connected");
                    const auto surface=BRep_Tool::Surface(lateral_faces.front());
                    BRepBuilderAPI_MakeFace make(surface,wire.Wire(),true);
                    if(!make.IsDone())throw std::runtime_error("Envelope face construction failed");
                    ShapeFix_Face fix(make.Face());fix.SetPrecision(tolerance);fix.SetMaxTolerance(10.*tolerance);fix.Perform();
                    BRepBuilderAPI_MakeFace oriented(surface,BRepTools::OuterWire(fix.Face()),true);
                    selected.Add(oriented.Face());
                } else select_at(exact_boundaries?pipe_shape:cut.Shape(),rim,[&](const TopoDS_Face& face) {
                    GeomAPI_ProjectPointOnSurf projection(rim,BRep_Tool::Surface(face));
                    return projection.NbPoints()&&projection.LowerDistance()<10.*tolerance;
                });
                std::vector<TopoDS_Shape> envelope;
                for(int k=support_count+1;k<=selected.Extent();++k)envelope.push_back(selected.FindKey(k));

                if(exact_boundaries)for(std::size_t end=0;end<2;++end) {
                    const auto& a=cap_contacts[end][0];const auto& b=cap_contacts[end][1];
                    if(a.Distance(b)<=tolerance)continue;
                    const auto center=end?last:first;
                    if(a.Distance(b)<10.*tolerance&&normal(item.supports[0].face,center).Dot(normal(item.supports[1].face,center))>1.-1.e-12)continue;
                    const auto mid=center.Translated((gp_Vec(center,a)+gp_Vec(center,b)).Normalized()*radius);
                    BRepBuilderAPI_MakeWire wire;
                    if(!cap_edges[end][0].IsNull())wire.Add(cap_edges[end][0]);
                    wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(a,mid,b).Value()).Edge());
                    if(!cap_edges[end][1].IsNull())wire.Add(cap_edges[end][1]);
                    if(!wire.IsDone())throw std::runtime_error("Contact cap boundary is not connected");
                    BRepBuilderAPI_MakeFace cap(wire.Wire(),true);
                    if(!cap.IsDone())throw std::runtime_error("Contact cap failed");
                    selected.Add(cap.Face());
                    if(joined_bands&&!route_closed&&
                            ((end==0&&part==0&& &item==&segments.front())||
                             (end==1&&part+1==pieces&& &item==&segments.back())))
                        route_bands.push_back(cap.Face());
                }
                if(!exact_boundaries)
                for(const auto& end:std::array{std::pair{first,tangent_first},std::pair{last,tangent_last}}) {
                    if(normal(item.supports[0].face,end.first).Dot(normal(item.supports[1].face,end.first))>1.-1.e-12)continue;
                    auto corner=section_corner(item,end.first,gp_Dir(end.second),source_station(end.first),tolerance);
                    const auto cap_inside=corner.Translated(gp_Vec(corner,end.first)*.05);
                    select_at(cut.Shape(),cap_inside,[&](const TopoDS_Face& face) {
                        const BRepAdaptor_Surface surface(face);
                        return surface.GetType()==GeomAbs_Plane&&surface.Plane().Axis().Direction().IsParallel(gp_Dir(end.second),1.e-7)&&surface.Plane().Distance(end.first)<10.*tolerance;
                    });
                }
                BRepBuilderAPI_Sewing sewing(10.*tolerance);
                for(int k=1;k<=selected.Extent();++k)sewing.Add(selected.FindKey(k));
                sewing.Perform();
                if(sewing.SewedShape().IsNull()||sewing.NbFreeEdges()||sewing.NbMultipleEdges()||sewing.SewedShape().ShapeType()!=TopAbs_SHELL) {
                    if(std::getenv("ZIMA_CPP_FILLET_END_TRACE")) {
                        std::fprintf(stderr,"Rolling shell: supports=%d/%d selected=%d free=%d multiple=%d first=(%.12g,%.12g,%.12g) last=(%.12g,%.12g,%.12g)\n",
                            int(BRepAdaptor_Surface(item.supports[0].face).GetType()),int(BRepAdaptor_Surface(item.supports[1].face).GetType()),selected.Extent(),sewing.NbFreeEdges(),sewing.NbMultipleEdges(),first.X(),first.Y(),first.Z(),last.X(),last.Y(),last.Z());
                        for(int e=1;e<=sewing.NbFreeEdges();++e) {
                            const BRepAdaptor_Curve c(sewing.FreeEdge(e));const auto a=c.Value(c.FirstParameter()),b=c.Value(c.LastParameter());
                            std::fprintf(stderr,"  free=%d type=%d from=(%.12g,%.12g,%.12g) to=(%.12g,%.12g,%.12g)\n",e,int(c.GetType()),a.X(),a.Y(),a.Z(),b.X(),b.Y(),b.Z());
                        }
                    }
                    throw std::runtime_error("Corner shell is not closed");
                }
                auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
                if(!BRepLib::OrientClosedSolid(solid)||!BRepCheck_Analyzer(solid).IsValid()) {
                    throw std::runtime_error("Corner shell is not a solid");
                }
                component.solid=solid;
                for(const auto& source:envelope) {
                    TopoDS_Shape mapped=source;
                    if(sewing.IsModifiedSubShape(source))mapped=sewing.ModifiedSubShape(source);
                    if(mapped.ShapeType()==TopAbs_FACE)component.faces.push_back(TopoDS::Face(mapped));
                }
            }
            if(component.faces.empty())throw std::runtime_error("Rolling route lost its contact surface");
            if(joined_bands) {
                route_envelopes.insert(route_envelopes.end(),component.faces.begin(),component.faces.end());
                continue;
            }

            if(result.solid.IsNull()){result=std::move(component);continue;}
            if(component_tools) {
                TopoDS_Compound compound;BRep_Builder builder;builder.MakeCompound(compound);
                for(const auto& shape:{result.solid,component.solid})for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())builder.Add(compound,it.Current());
                result.solid=compound;result.faces.insert(result.faces.end(),component.faces.begin(),component.faces.end());continue;
            }
            BRepAlgoAPI_Fuse fuse;fuse.SetArguments({result.solid});fuse.SetTools({component.solid});
            fuse.SetNonDestructive(true);fuse.SetFuzzyValue(tolerance);fuse.Build();
            if(!fuse.IsDone()||!BRepCheck_Analyzer(fuse.Shape()).IsValid())
                {throw std::runtime_error("Rolling route join failed");}
            result.faces.insert(result.faces.end(),component.faces.begin(),component.faces.end());
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> final_faces;TopExp::MapShapes(fuse.Shape(),TopAbs_FACE,final_faces);
            std::vector<TopoDS_Face> mapped;
            for(const auto& face:result.faces) {
                if(final_faces.Contains(face))mapped.push_back(face);
                for(const auto& changed:fuse.Modified(face))
                    if(changed.ShapeType()==TopAbs_FACE)mapped.push_back(TopoDS::Face(changed));
            }
            result.solid=fuse.Shape();result.faces=std::move(mapped);
        }
    }
    if(joined_bands) {
        BRepBuilderAPI_Sewing sewing(10.*tolerance);
        for(const auto& face:route_bands)sewing.Add(face);
        for(const auto& face:route_envelopes)sewing.Add(face);
        sewing.Perform();
        if(std::getenv("ZIMA_CPP_FILLET_END_TRACE"))
            std::fprintf(stderr,"Authored support bands=%zu envelopes=%zu free=%d multiple=%d\n",
                route_bands.size(),route_envelopes.size(),sewing.NbFreeEdges(),sewing.NbMultipleEdges());
        if(sewing.NbFreeEdges()||sewing.NbMultipleEdges()||sewing.SewedShape().ShapeType()!=TopAbs_SHELL)
            throw std::runtime_error("Authored support shell is not closed");
        auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
        if(!BRepLib::OrientClosedSolid(solid)||!BRepCheck_Analyzer(solid).IsValid())
            throw std::runtime_error("Authored support shell is not a solid");
        result.solid=solid;result.faces.clear();
        // A closed cut on a cylinder already supplies all exact support
        // bands. Intersecting its tangent envelope with the Body again can
        // create a duplicated contact seam. Reuse the shared support-patch
        // replacement, retaining these contacts instead of reintersecting them.
        result.replace_support_contacts=route_closed&&!adds&&
            BRepAdaptor_Surface(common_support->face).GetType()==GeomAbs_Cylinder;
        for(const auto& face:route_envelopes)
            result.faces.push_back(sewing.IsModified(face)?TopoDS::Face(sewing.Modified(face)):face);
    }
    return result;
}
}
