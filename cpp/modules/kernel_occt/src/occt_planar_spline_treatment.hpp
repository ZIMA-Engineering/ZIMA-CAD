#pragma once

#include "occt_edge_treatment_terminals.hpp"
#include <zima/kernel/occt_planar_edge_fillet.hpp>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace zima::kernel::planar_spline_treatment {

struct Tool {
    TopoDS_Shape solid;
    std::vector<TopoDS_Face> faces;
    bool adds_material{};
};

// A constant section on the rim of a right extrusion. The planar support is
// the fixed binormal: curvature sign changes never flip the moving section.
// This does not classify an arbitrary freeform surface from display samples.
inline std::optional<Tool> build(const TopoDS_Edge& edge,
        const TopoDS_Face& first_face,const TopoDS_Face& second_face,
        const TopoDS_Solid& material,bool rounded,double first_size,
        double second_size,double tolerance,const OcctPlanarEdgeEndFaces& ends,
        OcctPlanarEdgeEndMode end_mode) {
    const BRepAdaptor_Curve curve(edge);
    if(curve.GetType()!=GeomAbs_BSplineCurve)return {};
    const std::array supports{first_face,second_face};
    const BRepAdaptor_Surface first(first_face),second(second_face);
    const bool plane_first=first.GetType()==GeomAbs_Plane;
    if(!((plane_first&&second.GetType()==GeomAbs_SurfaceOfExtrusion)||
         (second.GetType()==GeomAbs_Plane&&first.GetType()==GeomAbs_SurfaceOfExtrusion)))return {};
    const auto& planar=plane_first?first:second;
    const auto& extrusion=plane_first?second:first;
    const auto plane=planar.Plane();
    const gp_Dir binormal=plane.Axis().Direction();
    if(!extrusion.Direction().IsParallel(binormal,1.e-10))return {};
    auto spline=curve.BSpline();
    for(int i=1;i<=spline->NbPoles();++i)
        if(plane.Distance(spline->Pole(i))>tolerance||spline->Weight(i)<=0.)return {};
    // The edge is the constant-height rim of this exact extrusion, not a
    // transverse intersection whose surface distances would vary along it.
    const BRepAdaptor_Curve2d rim(edge,supports[plane_first?1:0]);
    if(rim.GetType()!=GeomAbs_Line||std::abs(rim.Line().Direction().Y())>1.e-10)return {};
    const double low=curve.FirstParameter(),high=curve.LastParameter();
    if(!std::isfinite(low)||!std::isfinite(high)||high<=low)return {};
    spline=occ::down_cast<Geom_BSplineCurve>(spline->Copy());
    spline->Segment(low,high);
    // Preserve the established exact prism path for straight splines with
    // non-uniform parameter speed. Positive weights make this convex-hull
    // test independent of display sampling or selected parameter stations.
    const gp_Vec chord(curve.Value(low),curve.Value(high));
    if(chord.Magnitude()>tolerance) {
        const gp_Lin line(curve.Value(low),gp_Dir(chord));
        bool straight=true;
        for(int i=1;i<=spline->NbPoles();++i)
            if(line.Distance(spline->Pole(i))>tolerance){straight=false;break;}
        if(straight)return {};
    }
    const auto fail=[] {throw std::runtime_error("Edge treatment could not sweep the selected spline.");};
    const auto at=[&](double u) {
        gp_Pnt p;gp_Vec t;curve.D1(u,p,t);
        if(t.SquareMagnitude()<=1.e-18)fail();
        t.Normalize();return std::pair{p,t};
    };
    const auto [middle,middle_tangent]=at(.5*(low+high));
    const gp_Vec axial(binormal),lateral=axial.Crossed(middle_tangent);
    const double probe=std::min(std::min(first_size,second_size)*.01,
        std::max(100.*tolerance,1.e-4));
    const auto inward_sign=[&](const TopoDS_Face& face,const gp_Vec& direction) {
        const bool positive=BRepClass_FaceClassifier(face,middle.Translated(direction*probe),tolerance).State()==TopAbs_IN;
        const bool negative=BRepClass_FaceClassifier(face,middle.Translated(-direction*probe),tolerance).State()==TopAbs_IN;
        if(positive==negative)fail();
        return positive?1.:-1.;
    };
    const double lateral_sign=inward_sign(supports[plane_first?0:1],lateral);
    const double axial_sign=inward_sign(supports[plane_first?1:0],axial);
    const auto middle_inward=lateral*lateral_sign+axial*axial_sign;
    const auto inside=BRepClass3d_SolidClassifier(material,middle.Translated(middle_inward*probe),tolerance).State();
    const auto outside=BRepClass3d_SolidClassifier(material,middle.Translated(-middle_inward*probe),tolerance).State();
    const bool adds=inside==TopAbs_OUT&&outside==TopAbs_IN;
    if(!adds&&!(inside==TopAbs_IN&&outside==TopAbs_OUT))fail();

    struct Section {TopoDS_Wire wire;TopoDS_Edge treatment;gp_Pnt interior;};
    const auto section=[&](double u) {
        const auto [point,tangent]=at(u);
        const auto horizontal=axial.Crossed(tangent)*lateral_sign;
        const auto vertical=axial*axial_sign;
        // Canonical section traversal is independent of adjacency enumeration.
        // Keep A/B on their authored supports when that enumeration is reversed.
        const auto a=horizontal,b=vertical;
        const double a_size=plane_first?first_size:second_size;
        const double b_size=plane_first?second_size:first_size;
        const auto p=point.Translated(a*a_size),q=point.Translated(b*b_size);
        TopoDS_Edge treatment;
        if(rounded) {
            const auto center=point.Translated((a+b)*first_size);
            const auto half=center.Translated((a+b)*(-first_size/std::sqrt(2.)));
            treatment=BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(p,half,q).Value());
        } else treatment=BRepBuilderAPI_MakeEdge(p,q);
        BRepBuilderAPI_MakeWire wire;
        wire.Add(treatment);wire.Add(BRepBuilderAPI_MakeEdge(q,point));
        wire.Add(BRepBuilderAPI_MakeEdge(point,p));
        if(!wire.IsDone())fail();
        return Section{wire.Wire(),treatment,point.Translated((a*a_size+b*b_size)*.1)};
    };
    std::array<std::vector<TopoDS_Face>,2> terminals;
    std::array<double,2> extensions{};
    std::array<gp_Pnt,2> retained;
    for(std::size_t end=0;end<2;++end) {
        const auto [point,tangent]=at(end?high:low);
        const gp_Dir outward(end?tangent:-tangent);
        const auto& explicit_face=end?ends.last:ends.first;
        const bool automatic=end?ends.automatic_last:ends.automatic_first;
        if(!explicit_face.IsNull())
            terminals[end]=edge_treatment_terminals::selected_terminal_faces(material,
                first_face,second_face,point,outward,explicit_face,tolerance);
        else if(automatic&&end_mode==OcctPlanarEdgeEndMode::AutomaticBodyEnvelope)
            terminals[end]=edge_treatment_terminals::local_terminal_faces(material,
                first_face,second_face,point,tolerance,false);
        retained[end]=section(low+(end?.9:.1)*(high-low)).interior;
        for(const auto& face:terminals[end]) {
            const BRepAdaptor_Surface support(face);
            if(support.GetType()!=GeomAbs_Plane)return {};
            const auto cap=support.Plane();const gp_Vec normal(cap.Axis().Direction());
            const double retained_distance=gp_Vec(cap.Location(),retained[end]).Dot(normal);
            if(std::abs(retained_distance)<=tolerance)return {};
            const double sign=retained_distance>0.?1.:-1.;
            // Positive rational weights and the convex hull prove that the
            // complete authored route stays on this cap's retained side.
            // Do not globally clip a returning route crossing that plane.
            for(int i=1;i<=spline->NbPoles();++i)
                if(sign*gp_Vec(cap.Location(),spline->Pole(i)).Dot(normal)<-tolerance)return {};
            const double incidence=normal.Dot(gp_Vec(outward));
            if(std::abs(incidence)<=1.e-10)return {};
            const double travel=gp_Vec(point,cap.Location()).Dot(normal)/incidence;
            if(travel<-tolerance)return {};
            extensions[end]=std::max(extensions[end],std::max(0.,travel)+
                (first_size+second_size)/std::abs(incidence)+tolerance);
        }
    }
    const auto start=section(low);
    // Use parameter order consistently, independently of the face's edge
    // orientation. Both persisted end slots already use this same order.
    auto forward=edge;forward.Orientation(TopAbs_FORWARD);
    BRepOffsetAPI_MakePipeShell sweep(BRepBuilderAPI_MakeWire(forward).Wire());
    sweep.SetMode(binormal);sweep.SetTolerance(tolerance,tolerance,1.e-6);
    sweep.Add(start.wire,false,false);sweep.Build();
    if(!sweep.IsDone()||!sweep.MakeSolid()||sweep.Shape().IsNull()||
       sweep.ErrorOnSurface()>tolerance||!BRepCheck_Analyzer(sweep.Shape()).IsValid())fail();
    Tool result{sweep.Shape(),{},adds};
    for(const auto& generated:sweep.Generated(start.treatment))
        if(generated.ShapeType()==TopAbs_FACE)result.faces.push_back(TopoDS::Face(generated));
    if(result.faces.empty())fail();
    const auto mapped=[&](auto& operation,const std::vector<TopoDS_Face>& sources) {
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> current;
        TopExp::MapShapes(operation.Shape(),TopAbs_FACE,current);
        std::vector<TopoDS_Face> faces;
        const auto append=[&](const TopoDS_Shape& item) {
            if(item.ShapeType()==TopAbs_FACE&&current.Contains(item)&&
               std::ranges::none_of(faces,[&](const auto& f){return f.IsSame(item);}))
                faces.push_back(TopoDS::Face(item));
        };
        for(const auto& source:sources) {
            append(source);
            for(const auto& item:operation.Modified(source))append(item);
            for(const auto& item:operation.Generated(source))append(item);
        }
        return faces;
    };
    for(std::size_t end=0;end<2;++end)if(extensions[end]>tolerance) {
        const double u=end?high:low;const auto tail=section(u);
        const auto [point,tangent]=at(u);
        BRepPrimAPI_MakePrism prism(BRepBuilderAPI_MakeFace(tail.wire).Face(),
            (end?tangent:-tangent)*extensions[end],false,true);
        if(!prism.IsDone()||!BRepCheck_Analyzer(prism.Shape()).IsValid())fail();
        auto faces=result.faces;
        for(const auto& item:prism.Generated(tail.treatment))
            if(item.ShapeType()==TopAbs_FACE)faces.push_back(TopoDS::Face(item));
        BRepAlgoAPI_Fuse fuse;
        fuse.SetArguments({result.solid});fuse.SetTools({prism.Shape()});
        fuse.SetNonDestructive(true);fuse.SetRunParallel(false);
        fuse.SetToFillHistory(true);fuse.SetFuzzyValue(tolerance);fuse.Build();
        if(!fuse.IsDone()||fuse.Shape().IsNull()||!BRepCheck_Analyzer(fuse.Shape()).IsValid())fail();
        result.faces=mapped(fuse,faces);result.solid=fuse.Shape();
    }
    for(std::size_t end=0;end<2;++end)for(const auto& terminal:terminals[end]) {
        const auto plane_face=BRepBuilderAPI_MakeFace(BRepAdaptor_Surface(terminal).Plane()).Face();
        const auto halfspace=BRepPrimAPI_MakeHalfSpace(plane_face,retained[end]).Solid();
        BRepAlgoAPI_Common common;
        common.SetArguments({result.solid});common.SetTools({halfspace});
        common.SetNonDestructive(true);common.SetRunParallel(false);
        common.SetToFillHistory(true);common.SetFuzzyValue(tolerance);common.Build();
        if(!common.IsDone()||common.Shape().IsNull()||!BRepCheck_Analyzer(common.Shape()).IsValid())fail();
        result.faces=mapped(common,result.faces);result.solid=common.Shape();
    }
    if(result.faces.empty())fail();
    return result;
}
}
