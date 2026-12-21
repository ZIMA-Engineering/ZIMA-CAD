#include <zima/kernel/planar_profile.hpp>
#include <zima/kernel/occt_curve_data.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAlgoAPI_Section.hxx>
#include <BRep_Tool.hxx>
#include <Geom_SurfaceOfLinearExtrusion.hxx>
#include <Precision.hxx>
#include <TopoDS_Face.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <stdexcept>

namespace zima::kernel {
namespace {
// A plane through an entire closed linear extrusion cuts an affine copy
// of the generator. Recover that curve directly when the intersection is
// one complete edge at the generator seam. Fitting a second spline to the
// cut can perturb the trailing-edge tangent and therefore the circulation.
std::optional<BSplineGeometry> extrusion_section(const BRepAlgoAPI_Section& cut,
        const TopoDS_Edge& edge,const gp_Pln& plane) {
    TopoDS_Shape ancestor;
    if(!cut.HasAncestorFaceOn1(edge,ancestor))return {};
    const auto surface=Handle(Geom_SurfaceOfLinearExtrusion)::DownCast(
        BRep_Tool::Surface(TopoDS::Face(ancestor)));
    if(surface.IsNull())return {};
    const auto base=Handle(Geom_BSplineCurve)::DownCast(surface->BasisCurve());
    if(base.IsNull()||base->IsPeriodic()||!base->IsClosed())return {};
    const gp_Vec direction(surface->Direction()),normal(plane.Axis().Direction());
    const double denom=normal.Dot(direction);
    if(std::abs(denom)<1.e-6)return {};
    const auto project=[&](gp_Pnt p) {
        return p.Translated(direction*(gp_Vec(p,plane.Location()).Dot(normal)/denom));
    };
    const auto seam=BRep_Tool::Pnt(TopExp::FirstVertex(edge));
    if(project(base->StartPoint()).Distance(seam)>Precision::Confusion()||
       project(base->EndPoint()).Distance(seam)>Precision::Confusion())return {};
    auto result=capture_bspline_geometry(base);
    if(!result)return {};
    for(auto& pole:result->poles) {
        const auto p=project(gp_Pnt(pole.x,pole.y,pole.z));
        pole={p.X(),p.Y(),p.Z()};
    }
    return result;
}
} // namespace

std::vector<BSplineGeometry> planar_profile(const BodyResult& body,Vec3 origin,
                                            Vec3 horizontal,Vec3 vertical,Vec3 normal) try {
    const auto shape=read_calculated_body_shape(body);
    const gp_Pln plane(gp_Pnt(origin.x,origin.y,origin.z),gp_Dir(normal.x,normal.y,normal.z));
    BRepAlgoAPI_Section cut(shape,plane,false);
    cut.SetNonDestructive(true);
    cut.Approximation(true);
    cut.Build();
    if(!cut.IsDone())throw std::runtime_error("Section failed");
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> edges,vertices;
    TopExp::MapShapes(cut.Shape(),TopAbs_EDGE,edges);
    if(edges.IsEmpty())throw std::invalid_argument("Empty section");

    // Follow shared topological vertices. Never close a gap or join two
    // disjoint contours by proximity, even when the profiles almost touch.
    struct Link { int a,b; bool used{}; };
    std::vector<Link> links;
    std::vector<std::vector<int>> adjacent(2*edges.Extent()+1);
    for(int i=1;i<=edges.Extent();++i) {
        TopoDS_Vertex first,last;
        TopExp::Vertices(TopoDS::Edge(edges(i)),first,last,false);
        if(first.IsNull()||last.IsNull())throw std::invalid_argument("Unbounded section");
        const auto a=vertices.Add(first),b=vertices.Add(last);
        links.push_back({a,b});
        adjacent[a].push_back(i);
        adjacent[b].push_back(i);
    }
    for(int i=1;i<=vertices.Extent();++i)
        if(adjacent[i].size()!=2)throw std::invalid_argument("Open or branched section");
    std::vector<BSplineGeometry> result;
    int at=links.front().a;
    do {
        const auto& pair=adjacent[at];
        const int edge=links[pair.front()-1].used?pair.back():pair.front();
        auto& link=links[edge-1];
        if(link.used)throw std::invalid_argument("Invalid wire");
        link.used=true;
        const auto& segment=TopoDS::Edge(edges(edge));
        std::optional<BSplineGeometry> curve;
        if(edges.Extent()==1&&link.a==link.b)curve=extrusion_section(cut,segment,plane);
        if(!curve)curve=capture_bspline_geometry(BRepAdaptor_Curve(segment));
        if(!curve)throw std::runtime_error("Section curve missing");
        if(link.b==at) {
            std::ranges::reverse(curve->poles);
            std::ranges::reverse(curve->weights);
            std::ranges::reverse(curve->knots);
            const double sum=curve->knots.front()+curve->knots.back();
            for(auto& k:curve->knots)k=sum-k;
        }
        for(auto& p:curve->poles) {
            const auto project=[&](Vec3 axis) {
                return (p.x-origin.x)*axis.x+(p.y-origin.y)*axis.y+(p.z-origin.z)*axis.z;
            };
            p={project(horizontal),project(vertical),0.};
        }
        result.push_back(std::move(*curve));
        at=link.a==at?link.b:link.a;
    } while(at!=links.front().a);
    if(result.size()!=links.size())throw std::invalid_argument("Multiple section wires");
    return result;
} catch(const Standard_Failure&) {
    throw std::runtime_error("Section intersection failed");
}
} // namespace zima::kernel
