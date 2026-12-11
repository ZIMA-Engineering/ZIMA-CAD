#pragma once
#include "bounded_screw_surface.hpp"
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GeomConvert.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Pln.hxx>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

namespace zima::kernel::modeled_thread {
struct Section {
    Handle(Geom_BSplineCurve) curve;
    std::string role;
};
struct Face {
    TopoDS_Face shape;
    std::string role;
};
struct Solid {
    TopoDS_Solid shape;
    std::vector<Face> faces;
};

// One axial period, with the nominal-diameter crest at phase zero. The
// authored minor diameter is retained; rounded roots are tangent to the
// standard flanks, rather than replacing that diameter with a rounded table.
inline std::vector<Section> profile(double major,double minor,double pitch,
        bool external,bool whitworth) {
    if(!std::isfinite(major)||!std::isfinite(minor)||!std::isfinite(pitch)||
            minor<=0||major<=minor||pitch<=0)
        throw std::invalid_argument("Invalid modeled thread profile");
    std::vector<Section> result;
    const auto point=[](double z,double radius){return gp_Pnt(radius,0,z);};
    const auto line=[&](double z0,double r0,double z1,double r1,const char* role) {
        if(z1-z0<=1e-12)return;
        const auto edge=BRepBuilderAPI_MakeEdge(point(z0,r0),point(z1,r1)).Edge();
        double first,last;const auto curve=BRep_Tool::Curve(edge,first,last);
        result.push_back({GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(curve,first,last)),role});
    };
    const auto arc=[&](double center_z,double center_r,double radius,
            double first,double last,const char* role) {
        const auto at=[&](double angle){return point(center_z+radius*std::sin(angle),
            center_r+radius*std::cos(angle));};
        GC_MakeArcOfCircle curve(at(first),at((first+last)/2),at(last));
        if(!curve.IsDone())throw std::runtime_error("Cannot construct thread profile arc");
        result.push_back({GeomConvert::CurveToBSplineCurve(curve.Value()),role});
    };
    if(whitworth) {
        const double alpha=27.5*std::numbers::pi/180;
        const double radius=(pitch/(2*std::tan(alpha))-(major-minor))/
            (2*(1/std::sin(alpha)-1));
        const double width=radius*std::cos(alpha);
        if(radius<=1e-12||width>=pitch/4)
            throw std::invalid_argument("Thread diameters do not permit tangent 55 degree flanks");
        const double angle=std::numbers::pi/2-alpha;
        const double rise=radius*(1-std::sin(alpha));
        arc(-pitch/2,minor+radius,radius,std::numbers::pi,std::numbers::pi-angle,"root:leading");
        line(-pitch/2+width,minor+rise,-width,major-rise,"flank:leading");
        arc(0,major-radius,radius,-angle,angle,"crest");
        line(width,major-rise,pitch/2-width,minor+rise,"flank:trailing");
        arc(pitch/2,minor+radius,radius,std::numbers::pi+angle,std::numbers::pi,"root:trailing");
    } else if(external) {
        const double radius=7*std::sqrt(3.)*pitch/16-(major-minor);
        const double width=std::sqrt(3.)*radius/2;
        if(radius<=1e-12||width>=7*pitch/16)
            throw std::invalid_argument("Thread diameters do not permit tangent 60 degree flanks");
        arc(-pitch/2,minor+radius,radius,std::numbers::pi,2*std::numbers::pi/3,"root:leading");
        line(-pitch/2+width,minor+radius/2,-pitch/16,major,"flank:leading");
        line(-pitch/16,major,pitch/16,major,"crest");
        line(pitch/16,major,pitch/2-width,minor+radius/2,"flank:trailing");
        arc(pitch/2,minor+radius,radius,4*std::numbers::pi/3,std::numbers::pi,"root:trailing");
    } else {
        const double flank=pitch/16+(major-minor)/std::sqrt(3.);
        if(flank>pitch/2+1e-12)
            throw std::invalid_argument("Thread diameters do not permit 60 degree flanks");
        line(-pitch/2,minor,-flank,minor,"root:leading");
        line(-flank,minor,-pitch/16,major,"flank:leading");
        line(-pitch/16,major,pitch/16,major,"crest");
        line(pitch/16,major,flank,minor,"flank:trailing");
        line(flank,minor,pitch/2,minor,"root:trailing");
    }
    return result;
}

inline Solid make_solid(double major,double minor,double pitch,double length,
        bool external,bool whitworth,bool left_hand) {
    const auto sections=profile(major,minor,pitch,external,whitworth);
    if(!std::isfinite(length)||length<=0||length/pitch>std::numeric_limits<int>::max()-4)
        throw std::invalid_argument("Invalid modeled thread length");
    constexpr double surface_tolerance=1e-8,sewing_tolerance=1e-7;
    const auto slab=BRepPrimAPI_MakeCylinder(major+1,length).Shape();
    BRepBuilderAPI_Sewing sewing(sewing_tolerance);
    std::vector<Face> faces;
    for(int turn=-2;turn<=int(std::ceil(length/pitch))+1;++turn)
        for(const auto& section:sections) {
            const double low=section.curve->StartPoint().Z()+turn*pitch;
            const double high=section.curve->EndPoint().Z()+(turn+1)*pitch;
            if(high<=0||low>=length)continue;
            gp_Trsf translation;translation.SetTranslation(gp_Vec(0,0,turn*pitch));
            const auto curve=Handle(Geom_BSplineCurve)::DownCast(section.curve->Transformed(translation));
            const auto surface=bounded_screw::screw_surface(curve,gp_Ax1(gp_Pnt{},gp_Dir(0,0,1)),
                pitch,(left_hand?-1:1)*2*std::numbers::pi,surface_tolerance,major,9);
            BRepBuilderAPI_MakeFace face(surface.surface,surface_tolerance);
            if(!face.IsDone())throw std::runtime_error("Cannot construct thread flank");
            TopoDS_Shape bounded=face.Face();
            if(low<0||high>length) {
                BRepAlgoAPI_Common clip(bounded,slab);
                if(!clip.IsDone()||clip.HasErrors())throw std::runtime_error("Cannot trim thread end");
                bounded=clip.Shape();
            }
            sewing.Add(bounded);
            const auto role="thread:modeled:turn:"+std::to_string(turn)+":"+section.role;
            for(TopExp_Explorer it(bounded,TopAbs_FACE);it.More();it.Next())
                faces.push_back({TopoDS::Face(it.Current()),role});
        }
    sewing.Perform();
    const auto remap=[](auto& values,BRepBuilderAPI_Sewing& operation) {
        for(auto& face:values)if(operation.IsModifiedSubShape(face.shape)) {
            const auto changed=operation.ModifiedSubShape(face.shape);
            if(changed.ShapeType()!=TopAbs_FACE)throw std::runtime_error("Thread sewing changed face identity");
            face.shape=TopoDS::Face(changed);
        }
    };
    remap(faces,sewing);
    Handle(TopTools_HSequenceOfShape) ends[2]={new TopTools_HSequenceOfShape,new TopTools_HSequenceOfShape};
    for(int i=1;i<=sewing.NbFreeEdges();++i) {
        const auto edge=sewing.FreeEdge(i);Bnd_Box bounds;BRepBndLib::AddOptimal(edge,bounds,false,false);
        double x0,y0,z0,x1,y1,z1;bounds.Get(x0,y0,z0,x1,y1,z1);
        if(std::max(std::abs(z0),std::abs(z1))<1e-6)ends[0]->Append(edge);
        else if(std::max(std::abs(z0-length),std::abs(z1-length))<1e-6)ends[1]->Append(edge);
        else throw std::runtime_error("Thread has an open helical seam");
    }
    BRepBuilderAPI_Sewing closed(sewing_tolerance);closed.Add(sewing.SewedShape());
    for(int end=0;end<2;++end) {
        Handle(TopTools_HSequenceOfShape) wires=new TopTools_HSequenceOfShape;
        ShapeAnalysis_FreeBounds::ConnectEdgesToWires(ends[end],sewing_tolerance,false,wires);
        if(wires->Length()!=1)throw std::runtime_error("Thread end is not a single closed wire");
        BRepBuilderAPI_MakeFace cap(gp_Pln(gp_Pnt(0,0,end*length),gp_Dir(0,0,1)),TopoDS::Wire(wires->Value(1)),true);
        if(!cap.IsDone())throw std::runtime_error("Cannot close thread end");
        closed.Add(cap.Face());faces.push_back({cap.Face(),end?"thread:modeled:end":"thread:modeled:start"});
    }
    closed.Perform();remap(faces,closed);
    if(closed.NbFreeEdges()||closed.NbMultipleEdges()||closed.SewedShape().ShapeType()!=TopAbs_SHELL)
        throw std::runtime_error("Thread shell is not manifold");
    auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(closed.SewedShape())).Solid();
    if(!BRepLib::OrientClosedSolid(solid)||!BRepCheck_Analyzer(solid,true).IsValid())
        throw std::runtime_error("Thread solid is invalid");
    return {solid,std::move(faces)};
}
}
