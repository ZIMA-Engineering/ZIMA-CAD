#include <zima/kernel/occt_planar_edge_chamfer.hpp>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Tool.hxx>
#include <Geom_BSplineCurve.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <NCollection_List.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace zima::kernel;
void require(bool ok,const char* text) {if(!ok)throw std::runtime_error(text);}
double volume(const TopoDS_Shape& s) {
    GProp_GProps p;BRepGProp::VolumeProperties(s,p);return p.Mass();
}
struct Fixture {TopoDS_Shape body;TopoDS_Edge edge;TopoDS_Face plane,side;};
Fixture fixture(bool rational,bool top,bool transformed,bool reversed) {
    NCollection_Array1<gp_Pnt> poles(1,4);
    poles(1)={0.,0.,0.};poles(2)={25.,20.,0.};
    poles(3)={70.,-20.,0.};poles(4)={100.,0.,0.};
    NCollection_Array1<double> knots(1,2),weights(1,4);
    knots(1)=0.;knots(2)=1.;weights.Init(1.);
    if(rational){weights(2)=.8;weights(3)=1.3;}
    NCollection_Array1<int> mult(1,2);mult.Init(4);
    occ::handle<Geom_BSplineCurve> spline=new Geom_BSplineCurve(poles,weights,knots,mult,3);
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(spline));
    wire.Add(BRepBuilderAPI_MakeEdge(poles(4),gp_Pnt(100.,60.,0.)));
    wire.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(100.,60.,0.),gp_Pnt(0.,60.,0.)));
    wire.Add(BRepBuilderAPI_MakeEdge(gp_Pnt(0.,60.,0.),poles(1)));
    Fixture f;f.body=BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(wire.Wire()),gp_Vec(0.,0.,30.)).Shape();
    for(TopExp_Explorer ex(f.body,TopAbs_EDGE);ex.More();ex.Next()) {
        const auto e=TopoDS::Edge(ex.Current());const BRepAdaptor_Curve c(e);
        if(c.GetType()==GeomAbs_BSplineCurve&&std::abs(c.Value(c.FirstParameter()).Z()-(top?30.:0.))<1.e-8){f.edge=e;break;}
    }
    NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> adjacency;
    TopExp::MapShapesAndAncestors(f.body,TopAbs_EDGE,TopAbs_FACE,adjacency);
    require(!f.edge.IsNull(),"Fixture lost spline rim");
    for(const auto& item:adjacency.FindFromKey(f.edge)) {
        const auto face=TopoDS::Face(item);
        if(BRepAdaptor_Surface(face).GetType()==GeomAbs_Plane)f.plane=face;
        else f.side=face;
    }
    if(transformed) {
        gp_Trsf t;t.SetRotation(gp_Ax1(gp_Pnt(),gp_Dir(1.,2.,3.)),.71);
        t.SetTranslationPart(gp_Vec(51.,-23.,17.));
        BRepBuilderAPI_Transform move(f.body,t,true);
        f.edge=TopoDS::Edge(move.ModifiedShape(f.edge));
        f.plane=TopoDS::Face(move.ModifiedShape(f.plane));
        f.side=TopoDS::Face(move.ModifiedShape(f.side));f.body=move.Shape();
    }
    if(reversed)f.edge.Reverse();
    require(BRepCheck_Analyzer(f.body).IsValid(),"Invalid spline fixture");return f;
}

double distance(const gp_Pnt& p,const std::vector<TopoDS_Face>& faces) {
    double best=1.e30;const auto vertex=BRepBuilderAPI_MakeVertex(p).Vertex();
    for(const auto& face:faces) {
        BRepExtrema_DistShapeShape d(vertex,face);
        require(d.IsDone(),"Independent face-distance calculation failed");best=std::min(best,d.Value());
    }
    return best;
}

void tangent_contact(const gp_Pnt& p,const gp_Vec& expected,
        const std::vector<TopoDS_Face>& faces) {
    const TopoDS_Face* nearest{};double best=1.e30;
    for(const auto& face:faces) {
        const double d=distance(p,{face});
        if(d<best){best=d;nearest=&face;}
    }
    require(nearest,"Missing tangent contact surface");
    const auto surface=BRep_Tool::Surface(*nearest);
    GeomAPI_ProjectPointOnSurf project(p,surface);
    require(project.NbPoints()>0,"Contact normal projection failed");
    double u,v;project.LowerDistanceParameters(u,v);
    gp_Pnt actual;gp_Vec du,dv;surface->D1(u,v,actual,du,dv);
    auto normal=du.Crossed(dv);normal.Normalize();
    require(normal.Crossed(expected).Magnitude()<2.e-6,
        "Swept Fillet is not tangent to its authored support");
}

double verify(const Fixture& f,const TopoDS_Shape& result,
        const std::vector<TopoDS_Face>& faces,bool rounded,double horizontal,
        double vertical,bool top,bool transformed) {
    require(BRepCheck_Analyzer(result,true,true,false).IsValid(),"Sweep result is invalid");
    NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> adjacency;
    TopExp::MapShapesAndAncestors(result,TopAbs_EDGE,TopAbs_FACE,adjacency);
    for(int i=1;i<=adjacency.Extent();++i)
        require(BRep_Tool::Degenerated(TopoDS::Edge(adjacency.FindKey(i)))||adjacency.FindFromIndex(i).Size()==2,
            "Sweep left an open boundary or an internal sheet");
    int solids{};for(TopExp_Explorer ex(result,TopAbs_SOLID);ex.More();ex.Next())++solids;
    require(solids==1&&volume(result)>0.&&volume(result)<volume(f.body),"Sweep changed material sense or connectivity");
    require(!faces.empty(),"Sweep lost treatment ancestry");
    gp_Vec axial(0.,0.,top?-1.:1.),up(0.,0.,1.);
    if(transformed) {
        gp_Trsf t;t.SetRotation(gp_Ax1(gp_Pnt(),gp_Dir(1.,2.,3.)),.71);
        axial.Transform(t);up.Transform(t);
    }
    const BRepAdaptor_Curve c(f.edge);double maximum{};
    // Sample exact curve parameters, including both ends and the inflection.
    // Expected sections come from analytic normal-plane equations, never from
    // the sweep's sampling, triangulation or its own generated surface.
    for(int i=0;i<=24;++i) {
        const double u=c.FirstParameter()+(c.LastParameter()-c.FirstParameter())*i/24.;
        gp_Pnt p;gp_Vec tangent;c.D1(u,p,tangent);tangent.Normalize();
        const gp_Vec inward=up.Crossed(tangent);
        for(int j=0;j<=4;++j) {
            const double v=j/4.;gp_Pnt q;
            if(rounded)q=p.Translated(inward*(horizontal*(1.-std::cos(v*std::numbers::pi/2.)))+
                axial*(vertical*(1.-std::sin(v*std::numbers::pi/2.))));
            else q=p.Translated(inward*(horizontal*(1.-v))+axial*(vertical*v));
            // Oblique end caps trim the part of a section outside the Body.
            gp_Pnt local=q;
            if(transformed) {
                gp_Trsf t;t.SetRotation(gp_Ax1(gp_Pnt(),gp_Dir(1.,2.,3.)),.71);
                t.SetTranslationPart(gp_Vec(51.,-23.,17.));local.Transform(t.Inverted());
            }
            if(local.X()<-1.e-7||local.X()>100.+1.e-7)continue;
            const auto measured=distance(q,faces);
            if(measured>2.e-6)std::cerr<<"Section mismatch u="<<u<<" v="<<v<<" error="<<measured<<" rounded="<<rounded<<'\n';
            maximum=std::max(maximum,measured);
            if(rounded&&i>0&&i<24&&(j==0||j==4))
                tangent_contact(q,j==0?inward:axial,faces);
        }
    }
    require(maximum<2.e-6,"Sweep differs from the independent normal-section equations");
    return maximum;
}
}

int main() try {
    using namespace zima::kernel;double error{};int cases{};
    const auto start=std::chrono::steady_clock::now();
    for(int variant=0;variant<4;++variant) {
        const bool rational=variant&1,top=variant&2,transformed=variant==3,reversed=variant==2;
        const auto f=fixture(rational,top,transformed,reversed);
        for(double size:{2.,3.5}) {
            std::cout<<"Variant "<<variant<<" size "<<size<<std::endl;
            const std::array edges{f.edge};
            const auto fillet=occt_planar_edge_fillet(f.body,edges,size,1.e-7,{},OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
            require(!fillet.Generated(f.edge).IsEmpty(),"Fillet source identity was lost");
            require(fillet.analytic_removal_domains.empty(),"Spline sweep advertised a fabricated analytic line/circle");
            error=std::max(error,verify(f,fillet.Shape(),fillet.fillet_faces.at(0),true,size,size,top,transformed));++cases;
            for(int mode=0;mode<4;++mode) {
                const bool flip=mode==3;const auto support=flip?f.side:f.plane;
                const std::array selection{OcctPlanarEdgeChamferSelection{f.edge,support}};
                const auto kind=mode==0?OcctPlanarEdgeChamferMode::EqualDistance:
                    mode==2?OcctPlanarEdgeChamferMode::DistanceAngle:OcctPlanarEdgeChamferMode::TwoDistances;
                const double secondary=mode==2?std::numbers::pi/6.:mode==0?size:size*.6;
                const double b=mode==2?size*std::tan(secondary):secondary;
                const auto chamfer=occt_planar_edge_chamfer(f.body,selection,kind,size,secondary,1.e-7,{},{},OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
                require(!chamfer.Generated(f.edge).IsEmpty(),"Chamfer source identity was lost");
                error=std::max(error,verify(f,chamfer.Shape(),chamfer.chamfer_faces.at(0),false,flip?b:size,flip?size:b,top,transformed));++cases;
            }
        }
    }
    // Explicit caps retain authority independently of the automatic switch;
    // NoCut keeps the normal endpoint sections. These modes must not collapse
    // into the same result at an oblique endpoint.
    const auto f=fixture(false,false,false,false);
    OcctPlanarEdgeEndFaces ends;
    for(TopExp_Explorer ex(f.body,TopAbs_FACE);ex.More();ex.Next()) {
        const auto face=TopoDS::Face(ex.Current());const BRepAdaptor_Surface s(face);
        if(s.GetType()!=GeomAbs_Plane||!s.Plane().Axis().Direction().IsParallel(gp_Dir(1.,0.,0.),1.e-9))continue;
        if(s.Plane().Distance(gp_Pnt(0.,0.,0.))<1.e-7)ends.first=face;
        else if(s.Plane().Distance(gp_Pnt(100.,0.,0.))<1.e-7)ends.last=face;
    }
    require(!ends.first.IsNull()&&!ends.last.IsNull(),"Missing explicit endpoint fixture");
    const std::array edges{f.edge};const std::array explicit_ends{ends};
    for(bool rounded:{true,false}) {
        std::array<double,3> volumes{};
        for(int mode=0;mode<3;++mode) {
            const auto term=mode==0?OcctPlanarEdgeEndMode::AutomaticBodyEnvelope:OcctPlanarEdgeEndMode::Perpendicular;
            const auto selected=mode==2?std::span<const OcctPlanarEdgeEndFaces>(explicit_ends):std::span<const OcctPlanarEdgeEndFaces>{};
            if(rounded) {
                const auto r=occt_planar_edge_fillet(f.body,edges,3.,1.e-7,selected,term);
                volumes[mode]=volume(r.Shape());error=std::max(error,verify(f,r.Shape(),r.fillet_faces.at(0),true,3.,3.,false,false));
            } else {
                const auto r=occt_planar_edge_chamfer(f.body,edges,3.,1.e-7,selected,{},term);
                volumes[mode]=volume(r.Shape());error=std::max(error,verify(f,r.Shape(),r.chamfer_faces.at(0),false,3.,3.,false,false));
            }
            ++cases;
        }
        require(std::abs(volumes[0]-volumes[2])<1.e-6&&volumes[1]>volumes[0]+1.e-3,
            "Spline endpoint choices lost their authored termination");
    }
    std::cout<<cases<<" spline treatment cases; maximum independent section error="<<error
        <<" mm; elapsed="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
