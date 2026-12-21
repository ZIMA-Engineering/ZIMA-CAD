#include <zima/kernel/planar_profile.hpp>
#include <zima/kernel/occt_curve_data.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAlgoAPI_Section.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pln.hxx>
#include <algorithm>
#include <stdexcept>

namespace zima::kernel {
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
        auto curve=capture_bspline_geometry(BRepAdaptor_Curve(TopoDS::Edge(edges(edge))));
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
