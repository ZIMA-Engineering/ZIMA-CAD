// Independent constructions for the nine brep-bench dress-up cases in
// mitcad/Mitcad#576. See doc/BREP_EDGE_TESTS.md for equations and scope.
#include <zima/kernel/occt_planar_edge_chamfer.hpp>
#include <zima/kernel/occt_planar_edge_fillet.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <NCollection_IndexedMap.hxx>
#include <STEPControl_Reader.hxx>
#include <StepShape_AdvancedFace.hxx>
#include <StepShape_FaceBound.hxx>
#include <StepGeom_ToroidalSurface.hxx>
#include <StepData_StepModel.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopTools_ShapeMapHasher.hxx>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
using namespace zima::kernel;
constexpr double pi=std::numbers::pi;
using Map=NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher>;

void require(bool ok,const char* why) {
    if(!ok)throw std::runtime_error(why);
}

void near(double actual,double expected,const char* why) {
    if(!std::isfinite(actual)||std::abs(actual-expected)>1.e-6*std::abs(expected))
        throw std::runtime_error(std::string(why)+": "+std::to_string(actual)+
            " expected "+std::to_string(expected));
}

TopoDS_Shape prism(const std::vector<gp_Pnt>& pts,const gp_Vec& height) {
    BRepBuilderAPI_MakeWire wire;
    for(std::size_t i=0;i<pts.size();++i)
        wire.Add(BRepBuilderAPI_MakeEdge(pts[i],pts[(i+1)%pts.size()]).Edge());
    return BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(wire.Wire()).Face(),height).Shape();
}

auto edges_of(const TopoDS_Shape& part,auto pick) {
    Map map;TopExp::MapShapes(part,TopAbs_EDGE,map);
    std::vector<TopoDS_Edge> edges;
    for(int i=1;i<=map.Extent();++i) {
        const auto edge=TopoDS::Edge(map(i));
        const BRepAdaptor_Curve c(edge);
        if(pick(c.Value(.5*(c.FirstParameter()+c.LastParameter())),c))edges.push_back(edge);
    }
    return edges;
}

void check_body(const TopoDS_Shape& part,double volume,double area) {
    Map solids;TopExp::MapShapes(part,TopAbs_SOLID,solids);
    require(solids.Extent()==1&&BRepCheck_Analyzer(part).IsValid(),"Invalid solid");
    GProp_GProps v,a;
    BRepGProp::VolumeProperties(part,v,1.e-10);
    BRepGProp::SurfaceProperties(part,a,1.e-10);
    near(v.Mass(),volume,"Signed volume");
    near(a.Mass(),area,"Surface area");
}

void checked(const TopoDS_Shape& part) {
    Map solids;TopExp::MapShapes(part,TopAbs_SOLID,solids);
    require(solids.Extent()==1&&BRepCheck_Analyzer(part,true,false,true).IsValid(),"Invalid blend solid");
    BOPAlgo_ArgumentAnalyzer check;
    check.SetShape1(part);check.SelfInterMode()=true;check.Perform();
    require(!check.HasFaulty(),"Blend interference or aborted intersection check");
}

void blends(const TopoDS_Shape& stock,const TopoDS_Edge& edge,bool concave) {
    // Exact integral of X dY for the degree 4, 6 and 8 sections, scaled
    // to unit radius at the middle. Both spines are 10 mm long.
    constexpr double areas[]={9./20.,225./448.,1225./2304.};
    for(unsigned order=2;order<=4;++order) {
        const auto result=occt_planar_edge_fillet(stock,{&edge,1},1.,1.e-7,{},
            OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,{},{},order);
        checked(result.Shape());
        GProp_GProps volume;
        BRepGProp::VolumeProperties(result.Shape(),volume,1.e-10);
        near(volume.Mass(),concave?510.+10.*areas[order-2]:240.-10.*areas[order-2],
            "Blend volume");
        require(result.fillet_faces.at(0).size()==1,"Expected a single strip");
        const auto& face=result.fillet_faces[0].front();
        const BRepAdaptor_Surface strip(face);
        double a,b,c,d;BRepTools::UVBounds(face,a,b,c,d);
        for(double v:{c,.5*(c+d),d}) {
            const auto dt=strip.DN(.5*(a+b),v,1,0),d2=strip.DN(.5*(a+b),v,2,0);
            near(std::pow(dt.Magnitude(),3)/dt.Crossed(d2).Magnitude(),1.,"Midpoint radius");
            for(double u:{a,b}) {
                const auto t=strip.DN(u,v,1,0);
                const auto projected=[&](gp_Vec w){return concave?w.X():w.Y();};
                const bool normal_z=std::abs(t.Z())<std::abs(projected(t));
                for(unsigned k=1;k<=order+1;++k) {
                    const auto derivative=strip.DN(u,v,k,0);
                    const double component=std::abs(normal_z?derivative.Z():projected(derivative));
                    require(k<=order?component<1.e-6:component>1.e-4,"Wrong plane contact order");
                }
            }
        }
    }
}

template<class F> void reject(F attempt) {
    try {attempt();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid selection unexpectedly succeeded");
}

void check_step(const TopoDS_Shape& shape,double volume,double area) {
    std::ostringstream stream;BRepTools::Write(shape,stream);
    PlacedBody body;body.body.kernel_shape=stream.str();
    const char* path="brep-edge-gate.step";
    OcctKernel{}.export_step(std::vector<PlacedBody>{body},path);
    STEPControl_Reader reader;
    require(reader.ReadFile(path)==IFSelect_RetDone,"STEP not readable");
    std::filesystem::remove(path);
    // A round trip alone masks complementary regions on periodic faces.
    // In these two fixtures each toroidal patch has one outer loop.
    int rings=0;
    const auto model=reader.StepModel();
    for(int i=1;i<=model->NbEntities();++i) {
        const auto face=occ::down_cast<StepShape_AdvancedFace>(model->Value(i));
        if(face.IsNull()||!face->FaceGeometry()->IsKind(STANDARD_TYPE(StepGeom_ToroidalSurface)))
            continue;
        ++rings;
        require(face->NbBounds()==1&&face->BoundsValue(1)->Orientation()==face->SameSense(),
            "Inconsistent STEP torus seam winding");
    }
    require(rings==2,"Lost toroidal faces");
    require(reader.TransferRoots()>0,"STEP transfer failed");
    check_body(reader.OneShape(),volume,area);
}

void verify(const char* label,const TopoDS_Shape& stock,std::vector<TopoDS_Edge> edges,
        std::size_t count,double size,double volume,double area,bool chamfer=false,bool step=false) {
    std::cerr<<label<<'\n';
    require(edges.size()==count,"Wrong fixture edges");
    const auto owners=[&](const auto& lists) {
        require(lists.size()==count&&std::ranges::all_of(lists,[](const auto& f) {
            return !f.empty();
        }),"Lost face ancestry");
    };
    for(int pass=0;pass<2;++pass) {
        if(pass)std::ranges::reverse(edges);
        TopoDS_Shape shape;
        if(chamfer) {
            const auto c=occt_planar_edge_chamfer(stock,edges,size,1.e-7);
            owners(c.chamfer_faces);
            shape=c.Shape();
            if(count==12)for(const auto& faces:c.chamfer_faces)
                require(faces.size()==3,"Chamfer edge lost a cap or bevel");
        } else {
            const std::vector<std::size_t> routes(count,1);
            const auto f=occt_planar_edge_fillet(stock,edges,size,1.e-7,{},
                OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,routes);
            owners(f.fillet_faces);
            shape=f.Shape();
        }
        check_body(shape,volume,area);
        if(step)check_step(shape,volume,area);
    }
}
} // namespace

int main() try {
    const auto ell=prism({{0,0,0},{10,0,0},{10,0,3},{3,0,3},{3,0,10},{0,0,10}},{0,10,0});
    const auto inside=edges_of(ell,[](gp_Pnt p,const auto&) {return p.Distance({3,5,3})<1.e-8;});
    verify("L round",ell,inside,1,7,615.1548999352503,492.98672286269283);
    verify("L bevel",ell,inside,1,7,755,509.99494936611666,true);
    const auto broken=prism({{0,0,0},{10,0,0},{10,9.9999,0},{9.9999,10,0},{0,10,0}},{0,0,5});
    verify("Consumed land",broken,edges_of(broken,[](gp_Pnt p,const auto&) {
        return p.X()>9.999&&p.Y()>9.999&&std::abs(p.Z()-2.5)<1.e-8;
    }),2,1,498.9269908169872,397.42477796076935);
    const auto slab=BRepPrimAPI_MakeBox(10,4,6).Shape();
    const auto rims=edges_of(slab,[](gp_Pnt p,const auto&) {
        return std::abs(p.X()-5)<1.e-8&&std::abs(p.Z()-6)<1.e-8;
    });
    const auto start=TopExp::FirstVertex(rims.front());
    reject([&]{(void)occt_variable_fillet(slab,rims,start,1.,2.,1.e-7);});
    reject([&]{(void)occt_variable_fillet(slab,{rims.data(),1},start,7.,1.,1.e-7);});
    const auto linear=occt_variable_fillet(slab,{rims.data(),1},start,2.,1.,1.e-7);
    checked(linear.Shape());
    GProp_GProps tapered;BRepGProp::VolumeProperties(linear.Shape(),tapered,1.e-10);
    near(tapered.Mass(),240.-10.*(1.-pi/4.)*7./3.,"Linear radius on straight edge");
    blends(ell,inside.front(),true);
    blends(slab,rims.front(),false);
    reject([&]{(void)occt_planar_edge_fillet(slab,rims,1.,1.e-7,{},
        OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,{},{},4);});
    reject([&]{(void)occt_planar_edge_fillet(slab,{rims.data(),1},4.,1.e-7,{},
        OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,{},{},4);});
    verify("Half round",slab,rims,2,2,222.83185307179588,227.39822368615503);
    verify("Block ridge",slab,rims,2,2,200,216.5685424949238,true);
    const auto circles=[](gp_Pnt,const auto& curve){return curve.GetType()==GeomAbs_Circle;};
    const auto bore=BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox({-10,-10,0},20,20,2).Shape(),
        BRepPrimAPI_MakeCylinder(3,2).Shape()).Shape();
    verify("Hole waist",bore,edges_of(bore,circles),2,1,
        734.7586624846977,925.8594996794824,false,true);
    const auto boss=BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox({-20,-20,0},40,40,4).Shape(),
        BRepPrimAPI_MakeCylinder(gp_Ax2({0,0,4},{0,0,1}),5,4).Shape()).Shape();
    verify("Boss S",boss,edges_of(boss,circles),2,2,
        6718.978234245993,3911.7283818781953,false,true);
    const double peak=5+4*std::tan(pi/360);
    const auto ridge=prism({{0,0,0},{8,0,0},{8,5,0},{4,peak,0},{0,5,0}},{0,0,6});
    verify("Shallow ridge",ridge,edges_of(ridge,[&](gp_Pnt p,const auto&) {
        return p.Distance({4,peak,3})<1.e-8;
    }),1,180,240.7947137228925,236.26625383031265);
    {
        // Equal bevels on a regular octahedron leave six square caps and
        // eight smaller equilateral triangles in addition to the 12 strips.
        BRepBuilderAPI_Sewing sewing(1.e-7);
        for(double x:{-10.,10.})for(double y:{-10.,10.})for(double z:{-10.,10.}) {
            const gp_Pnt a(x,0,0),b(0,y,0),c(0,0,z);
            BRepBuilderAPI_MakeWire loop;
            for(const auto& edge:{BRepBuilderAPI_MakeEdge(a,b).Edge(),
                    BRepBuilderAPI_MakeEdge(b,c).Edge(),BRepBuilderAPI_MakeEdge(c,a).Edge()})
                loop.Add(edge);
            sewing.Add(BRepBuilderAPI_MakeFace(loop.Wire()).Face());
        }
        sewing.Perform();
        auto oct=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
        require(BRepLib::OrientClosedSolid(oct),"Octahedron fixture is open");
        verify("Octahedron",oct,edges_of(oct,[](auto,const auto&){return true;}),
            12,std::sqrt(6.),2752./3.,64.*std::sqrt(3.)+192.*std::sqrt(2.)+96.,true);
    }
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
