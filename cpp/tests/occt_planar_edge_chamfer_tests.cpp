#include <zima/kernel/occt_planar_edge_chamfer.hpp>
#include "edge_treatment_terminal_fixture.hpp"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeWedge.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <TopoDS_Shape.hxx>
#include <NCollection_List.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <ranges>
#include <stdexcept>
#include <vector>

#include "closed_support_chamfer_fixture.hpp"
#include "open_support_chamfer_fixture.hpp"

namespace {

void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

double volume(const TopoDS_Shape& shape) {
    GProp_GProps properties;
    BRepGProp::VolumeProperties(shape,properties);
    return std::abs(properties.Mass());
}

double area(const TopoDS_Shape& shape) {
    GProp_GProps properties;
    BRepGProp::SurfaceProperties(shape,properties);
    return std::abs(properties.Mass());
}

void near(double actual,double expected,const char* message) {
    if(std::abs(actual-expected)>
            1.0e-7*std::max({1.,std::abs(actual),std::abs(expected)}))
        throw std::runtime_error(std::string(message)+": "+
            std::to_string(actual)+" != "+std::to_string(expected));
}

std::vector<TopoDS_Edge> vertical_edges(const TopoDS_Shape& shape,
        double height) {
    std::vector<TopoDS_Edge> result;
    for(TopExp_Explorer item(shape,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        if(curve.GetType()!=GeomAbs_Line)continue;
        TopoDS_Vertex first_vertex,last_vertex;
        TopExp::Vertices(edge,first_vertex,last_vertex);
        if(first_vertex.IsNull()||last_vertex.IsNull())continue;
        const auto first=BRep_Tool::Pnt(first_vertex);
        const auto last=BRep_Tool::Pnt(last_vertex);
        if(std::abs(first.X()-last.X())<1.0e-9&&
           std::abs(first.Y()-last.Y())<1.0e-9&&
           std::abs(std::abs(first.Z()-last.Z())-height)<1.0e-9&&
           std::ranges::none_of(result,[&](const auto& current) {
               return current.IsSame(edge);
           }))result.push_back(edge);
    }
    return result;
}

std::vector<TopoDS_Edge> edges_at_point(const TopoDS_Shape& shape,
        const gp_Pnt& point) {
    std::vector<TopoDS_Edge> result;
    for(TopExp_Explorer item(shape,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> vertices;
        TopExp::MapShapes(edge,TopAbs_VERTEX,vertices);
        if(std::ranges::none_of(std::views::iota(1,vertices.Extent()+1),
                [&](int index) {
                    return BRep_Tool::Pnt(TopoDS::Vertex(
                        vertices.FindKey(index))).Distance(point)<=1.0e-9;
                }))continue;
        if(std::ranges::none_of(result,[&](const auto& current) {
                return current.IsSame(edge);
            }))result.push_back(edge);
    }
    return result;
}

TopoDS_Edge straight_edge_between(const TopoDS_Shape& shape,
        const gp_Pnt& first,const gp_Pnt& second,
        double tolerance=1.0e-7) {
    for(TopExp_Explorer item(shape,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        if(curve.GetType()!=GeomAbs_Line)continue;
        const auto a=curve.Value(curve.FirstParameter());
        const auto b=curve.Value(curve.LastParameter());
        if((a.Distance(first)<=tolerance&&b.Distance(second)<=tolerance)||
           (a.Distance(second)<=tolerance&&b.Distance(first)<=tolerance))
            return edge;
    }
    return {};
}

void verify_node(const TopoDS_Shape& input,
        std::vector<TopoDS_Edge> edges,double distance,
        const char* message) {
    const auto custom=zima::kernel::occt_planar_edge_chamfer(
        input,edges,distance,1.0e-7);
    require(BRepCheck_Analyzer(custom.Shape(),true,true,false).IsValid()&&
            custom.chamfer_faces.size()==edges.size()&&
            std::ranges::all_of(custom.chamfer_faces,
                [](const auto& faces) {return !faces.empty();}),message);
    for(const auto& edge:edges) {
        const bool generated=std::ranges::any_of(custom.Generated(edge),
            [](const auto& shape) {
                return shape.ShapeType()==TopAbs_FACE&&
                    BRepAdaptor_Surface(TopoDS::Face(shape),true).
                        GetType()==GeomAbs_Plane;
            });
        require(generated,
            "ZIMA Chamfer node lost edge-to-face ancestry");
    }
    std::reverse(edges.begin(),edges.end());
    const auto reversed=zima::kernel::occt_planar_edge_chamfer(
        input,edges,distance,1.0e-7);
    require(BRepCheck_Analyzer(reversed.Shape(),true,true,false).IsValid(),
        "Reordered ZIMA Chamfer node is invalid");
    near(volume(reversed.Shape()),volume(custom.Shape()),
        "ZIMA Chamfer node depends on selection order");
    BRepFilletAPI_MakeChamfer occt(input);
    for(const auto& edge:edges)occt.Add(distance,edge);
    occt.Build();
    require(occt.IsDone()&&!occt.Shape().IsNull()&&
            BRepCheck_Analyzer(occt.Shape(),true,true,false).IsValid(),
        "OCCT comparison Chamfer node failed");
    near(volume(custom.Shape()),volume(occt.Shape()),
        "ZIMA Chamfer node differs from OCCT");
}

TopoDS_Shape concave_prism(double height) {
    const std::array points{gp_Pnt(0,0,0),gp_Pnt(30,0,0),
        gp_Pnt(30,10,0),gp_Pnt(10,10,0),gp_Pnt(10,30,0),
        gp_Pnt(0,30,0)};
    BRepBuilderAPI_MakeWire wire;
    for(std::size_t index=0;index<points.size();++index)
        wire.Add(BRepBuilderAPI_MakeEdge(points[index],
            points[(index+1)%points.size()]).Edge());
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,height),false,true);
    prism.Build();
    require(prism.IsDone(),"Concave prism fixture failed");
    return prism.Shape();
}

TopoDS_Shape triangular_prism(double angle_degrees,double length,
        double height) {
    const double angle=angle_degrees*std::numbers::pi/180.;
    const gp_Pnt origin(0,0,0),first(length,0,0),
        second(length*std::cos(angle),length*std::sin(angle),0);
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(origin,first).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(first,second).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(second,origin).Edge());
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,height),false,true);
    prism.Build();
    require(prism.IsDone(),"Triangular prism fixture failed");
    return prism.Shape();
}

TopoDS_Shape blind_pocket() {
    BRepAlgoAPI_Cut cut(BRepPrimAPI_MakeBox(30,30,30).Shape(),
        BRepPrimAPI_MakeBox(gp_Pnt(9,9,18),
            gp_Pnt(21,21,31)).Shape());
    cut.Build();
    require(cut.IsDone()&&!cut.Shape().IsNull()&&
            BRepCheck_Analyzer(cut.Shape(),true,true,false).IsValid(),
        "Blind-pocket fixture failed");
    return cut.Shape();
}

TopoDS_Shape through_notch() {
    BRepAlgoAPI_Cut cut(BRepPrimAPI_MakeBox(30,30,30).Shape(),
        BRepPrimAPI_MakeBox(gp_Pnt(-1,9,9),
            gp_Pnt(31,21,21)).Shape());
    cut.Build();
    require(cut.IsDone()&&!cut.Shape().IsNull()&&
            BRepCheck_Analyzer(cut.Shape(),true,true,false).IsValid(),
        "Through-notch fixture failed");
    return cut.Shape();
}

TopoDS_Shape side_reaching_pocket() {
    BRepAlgoAPI_Cut cut(BRepPrimAPI_MakeBox(30,30,30).Shape(),
        BRepPrimAPI_MakeBox(gp_Pnt(9,-1,18),
            gp_Pnt(21,21,31)).Shape());
    cut.Build();
    require(cut.IsDone()&&!cut.Shape().IsNull()&&
            BRepCheck_Analyzer(cut.Shape(),true,true,false).IsValid(),
        "Side-reaching pocket fixture failed");
    return cut.Shape();
}

TopoDS_Shape staggered_boxes() {
    BRepAlgoAPI_Fuse fuse(BRepPrimAPI_MakeBox(30,30,10).Shape(),
        BRepPrimAPI_MakeBox(gp_Pnt(5,5,10),
            gp_Pnt(25,25,20)).Shape());
    fuse.Build();
    require(fuse.IsDone()&&!fuse.Shape().IsNull()&&
            BRepCheck_Analyzer(fuse.Shape(),true,true,false).IsValid(),
        "Staggered-box fixture failed");
    return fuse.Shape();
}

void verify_result(const TopoDS_Shape& input,
        const std::vector<TopoDS_Edge>& edges,double distance,
        double expected_volume,int expected_face_count,
        double tolerance=1.0e-7) {
    const auto custom=zima::kernel::occt_planar_edge_chamfer(
        input,edges,distance,tolerance);
    require(!custom.Shape().IsNull()&&custom.history&&
            BRepCheck_Analyzer(custom.Shape(),true,true,false).IsValid()&&
            custom.treatment_domains.size()==edges.size()&&
            custom.chamfer_faces.size()==edges.size()&&
            std::ranges::all_of(custom.chamfer_faces,
                [](const auto& faces){return !faces.empty();}),
        "Custom planar Chamfer omitted its valid body, history or faces");
    for(const auto& domain:custom.treatment_domains) {
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> domain_faces;
        TopExp::MapShapes(domain,TopAbs_FACE,domain_faces);
        require(domain_faces.Extent()==5,
            "Custom Chamfer tool is not one exact triangular prism");
    }
    for(const auto& faces:custom.chamfer_faces)
        for(const auto& face:faces) {
            require(BRepAdaptor_Surface(face,true).GetType()==GeomAbs_Plane,
                "Custom Chamfer face is not an exact plane");
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> boundary_edges;
            TopExp::MapShapes(face,TopAbs_EDGE,boundary_edges);
            require(boundary_edges.Extent()==4,
                "Custom Chamfer face is not bounded by four exact lines");
            for(int index=1;index<=boundary_edges.Extent();++index)
                require(BRepAdaptor_Curve(TopoDS::Edge(
                            boundary_edges.FindKey(index))).GetType()==
                            GeomAbs_Line,
                    "Custom Chamfer face contains a non-linear boundary");
        }
    for(std::size_t index=0;index<edges.size();++index) {
        bool generated_face_found=false;
        for(const auto& descendant:custom.Generated(edges[index]))
            if(descendant.ShapeType()==TopAbs_FACE&&
               BRepAdaptor_Surface(TopoDS::Face(descendant),true).GetType()==
                   GeomAbs_Plane)
                generated_face_found=true;
        require(generated_face_found,
            "Custom Chamfer adapter omitted edge-to-face ancestry");
    }
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> result_edges;
    TopExp::MapShapes(custom.Shape(),TopAbs_EDGE,result_edges);
    for(int index=1;index<=result_edges.Extent();++index) {
        const BRepAdaptor_Curve curve(
            TopoDS::Edge(result_edges.FindKey(index)));
        require(GCPnts_AbscissaPoint::Length(
                    curve,curve.FirstParameter(),curve.LastParameter())>
                    1.0e-7,
            "Custom Chamfer produced a degenerate result edge");
    }
    near(volume(custom.Shape()),expected_volume,
        "Custom planar Chamfer volume is wrong");
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> result_faces;
    TopExp::MapShapes(custom.Shape(),TopAbs_FACE,result_faces);
    require(result_faces.Extent()==expected_face_count,
        "Custom planar Chamfer retained auxiliary coplanar faces");
}

void verify_asymmetric(const TopoDS_Shape& input,const TopoDS_Edge& edge,
        const TopoDS_Face& distance_a_face,
        zima::kernel::OcctPlanarEdgeChamferMode mode,double distance_a,
        double distance_b_or_angle,double expected_distance_b,
        double edge_length) {
    const std::array selections{
        zima::kernel::OcctPlanarEdgeChamferSelection{
            edge,distance_a_face}};
    const auto custom=zima::kernel::occt_planar_edge_chamfer(
        input,selections,mode,distance_a,distance_b_or_angle,1.0e-7);
    require(BRepCheck_Analyzer(custom.Shape(),true,true,false).IsValid()&&
            custom.chamfer_faces.size()==1&&
            custom.chamfer_faces.front().size()==1,
        "Asymmetric custom Chamfer did not produce one valid exact face");
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> edge_faces;
    TopExp::MapShapesAndAncestors(input,TopAbs_EDGE,TopAbs_FACE,edge_faces);
    const int edge_index=edge_faces.FindIndex(edge);
    require(edge_index!=0,
        "Asymmetric Chamfer fixture edge has no supports");
    TopoDS_Face other_face;
    for(NCollection_List<TopoDS_Shape>::Iterator iterator(
            edge_faces.FindFromIndex(edge_index));
        iterator.More();iterator.Next()) {
        const auto candidate=TopoDS::Face(iterator.Value());
        if(!candidate.IsSame(distance_a_face))other_face=candidate;
    }
    require(!other_face.IsNull(),
        "Asymmetric Chamfer fixture lost its second support");
    const auto treatment=custom.chamfer_faces.front().front();
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> vertices;
    TopExp::MapShapes(treatment,TopAbs_VERTEX,vertices);
    const auto source_line=BRepAdaptor_Curve(edge).Line();
    const auto tangent_distance=[&](const TopoDS_Face& support) {
        const auto plane=BRepAdaptor_Surface(support,true).Plane();
        double found=-1.;
        for(int index=1;index<=vertices.Extent();++index) {
            const auto point=BRep_Tool::Pnt(
                TopoDS::Vertex(vertices.FindKey(index)));
            if(plane.Distance(point)<=1.0e-7)
                found=source_line.Distance(point);
        }
        return found;
    };
    near(tangent_distance(distance_a_face),distance_a,
        "Custom Chamfer lost distance A on its stable support");
    near(tangent_distance(other_face),expected_distance_b,
        "Custom Chamfer calculated the wrong second distance");
    near(volume(custom.Shape()),volume(input)-
            .5*distance_a*expected_distance_b*edge_length,
        "Asymmetric custom Chamfer volume is wrong");
}

struct AngledEndFixture {
    TopoDS_Shape shape;
    TopoDS_Edge edge;
    zima::kernel::OcctPlanarEdgeEndFaces ends;
};

AngledEndFixture angled_end_fixture() {
    AngledEndFixture fixture;
    fixture.shape=BRepPrimAPI_MakeWedge(30.,24.,40.,12.).Shape();
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> edge_faces;
    TopExp::MapShapesAndAncestors(fixture.shape,TopAbs_EDGE,TopAbs_FACE,
        edge_faces);
    for(TopExp_Explorer item(fixture.shape,TopAbs_EDGE);
            item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        const int support_index=edge_faces.FindIndex(edge);
        if(curve.GetType()!=GeomAbs_Line||support_index==0||
           edge_faces.FindFromIndex(support_index).Size()!=2)continue;
        const gp_Dir tangent(gp_Vec(curve.Value(curve.FirstParameter()),
            curve.Value(curve.LastParameter())));
        for(TopExp_Explorer face(fixture.shape,TopAbs_FACE);
                face.More();face.Next()) {
            const auto candidate=TopoDS::Face(face.Current());
            bool support=false;
            for(const auto& adjacent:edge_faces.FindFromIndex(support_index))
                support|=candidate.IsSame(adjacent);
            const BRepAdaptor_Surface surface(candidate,true);
            if(support||surface.GetType()!=GeomAbs_Plane)continue;
            const double incidence=std::abs(
                surface.Plane().Axis().Direction().Dot(tangent));
            if(incidence<=0.05||incidence>=0.999)continue;
            const auto first_point=curve.Value(curve.FirstParameter());
            const auto last_point=curve.Value(curve.LastParameter());
            const bool first=surface.Plane().Distance(first_point)<=1.0e-7&&
                BRepClass_FaceClassifier(candidate,first_point,
                    1.0e-7).State()==TopAbs_ON;
            const bool last=surface.Plane().Distance(last_point)<=1.0e-7&&
                BRepClass_FaceClassifier(candidate,last_point,
                    1.0e-7).State()==TopAbs_ON;
            if(first==last)continue;
            fixture.edge=edge;
            (first?fixture.ends.first:fixture.ends.last)=candidate;
            return fixture;
        }
    }
    throw std::runtime_error(
        "Wedge fixture did not expose a straight edge with an angled end face");
}

// An open channel has two concave longitudinal edges. Both meet
// convex rim edges at the same end, and one rim turns another corner.
void verify_mixed_channel() {
    const std::array p{gp_Pnt(-30,0,0),gp_Pnt(-30,40,0),gp_Pnt(-50,40,0),
        gp_Pnt(-50,-20,0),gp_Pnt(20,-19,0),gp_Pnt(20,50,0),
        gp_Pnt(0,50,0),gp_Pnt(0,0,0)};
    BRepBuilderAPI_MakeWire wire;
    for(std::size_t i=0;i<p.size();++i)
        wire.Add(BRepBuilderAPI_MakeEdge(p[i],p[(i+1)%p.size()]).Edge());
    const gp_Vec length(0,0,60);
    const auto body=BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(wire.Wire()).Face(),
        length).Shape();
    const auto edge=[&](gp_Pnt x,gp_Pnt y){return straight_edge_between(body,x,y);};
    const std::vector<TopoDS_Edge> all{edge(p[7],p[7].Translated(length)),
        edge(p[7],p[0]),edge(p[7],p[6]),edge(p[0],p[0].Translated(length)),
        edge(p[0],p[1]),edge(p[1],p[2])};
    const auto check=[&](std::vector<TopoDS_Edge> edges,double d,int nodes) {
        const auto result=zima::kernel::occt_planar_edge_chamfer(body,edges,d,1.e-7);
        require(BRepCheck_Analyzer(result.Shape(),true,true,false).IsValid(),
            "Invalid mixed channel Chamfer");
        // Each mixed miter is a single plane shared by all incident edges.
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> patches;
        for(const auto& e:edges) {
            for(const auto& face:result.Generated(e)) {
                if(face.ShapeType()!=TopAbs_FACE)continue;
                int owners=0;
                for(const auto& candidate:edges)
                    if(std::ranges::any_of(result.Generated(candidate),
                        [&](const auto& other){return face.IsSame(other);}))++owners;
                if(owners<2)continue;
                const auto f=TopoDS::Face(face);
                require(BRepAdaptor_Surface(f).GetType()==GeomAbs_Plane,
                    "Mixed miter must remain planar");
                near(area(f),d*d*(owners==3?1.5*std::sqrt(3.):std::sqrt(2.)),
                    "Incorrect mixed miter profile");
                patches.Add(f);
            }
        }
        require(patches.Extent()==nodes,"Mixed channel lost a shared Chamfer face");
        return result.Shape();
    };
    for(const double d:{.5,5.}) {
        for(const auto [i,j]:{std::pair{0,1},{0,2},{3,1},{3,4}}) {
            const auto pair=check({all[i],all[j]},d,1);
            const auto reverse=check({all[j],all[i]},d,1);
            near(volume(pair),volume(reverse),"Mixed pair depends on selection order");
            near(area(pair),area(reverse),"Reordered mixed pair changed its surface");
        }
        const auto full=check(all,d,2);
        BRepFilletAPI_MakeChamfer reference(body);
        for(const auto& e:all)reference.Add(d,e);
        reference.Build();
        require(reference.IsDone(),"Reference channel Chamfer failed");
        near(volume(full),volume(reference.Shape()),"Six-edge Chamfer volume differs from OCCT");
        near(area(full),area(reference.Shape()),"Six-edge Chamfer area differs from OCCT");
        const auto reverse=check({all.rbegin(),all.rend()},d,2);
        near(volume(full),volume(reverse),"Reordered channel Chamfer changed volume");
        near(area(full),area(reverse),"Reordered channel Chamfer changed area");
    }
}

void verify_disjoint_rounded_rims() {
    constexpr double width=40.,length=60.,height=5.,radius=3.,distance=1.;
    const auto box=BRepPrimAPI_MakeBox(width,length,height).Shape();
    BRepFilletAPI_MakeFillet round(box);
    for(const auto& edge:vertical_edges(box,height))round.Add(radius,edge);
    round.Build();
    require(round.IsDone(),"Could not round the four plate corners");

    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> edges;
    TopExp::MapShapes(round.Shape(),TopAbs_EDGE,edges);
    std::array<std::vector<TopoDS_Edge>,2> rims;
    for(int i=1;i<=edges.Extent();++i) {
        const auto edge=TopoDS::Edge(edges.FindKey(i));
        const BRepAdaptor_Curve curve(edge);
        const double z=curve.Value(.5*(curve.FirstParameter()+curve.LastParameter())).Z();
        if(std::abs(z)<1.e-8)rims[0].push_back(edge);
        if(std::abs(z-height)<1.e-8)rims[1].push_back(edge);
    }
    require(rims[0].size()==8&&rims[1].size()==8,"Missing rounded plate rim");
    // Interleaving must not join contours or change the source-edge mapping.
    std::vector<TopoDS_Edge> selection;
    for(std::size_t i=0;i<rims[0].size();++i)
        for(const auto& rim:rims)selection.push_back(rim[i]);
    const auto result=zima::kernel::occt_planar_edge_chamfer(
        round.Shape(),selection,distance,1.e-7);
    require(BRepCheck_Analyzer(result.shape).IsValid()&&
            result.source_edges.size()==selection.size()&&
            result.treatment_domains.size()==selection.size()&&
            result.chamfer_faces.size()==selection.size(),
        "Two rounded rims must give one valid result with complete history");
    // Integrate the area removed at offset u, P*u - pi*u^2, on both sides.
    constexpr double perimeter=2.*(width+length-4.*radius)+2.*std::numbers::pi*radius;
    near(volume(round.Shape())-volume(result.shape),
        distance*distance*(perimeter-2.*std::numbers::pi*distance/3.),
        "The two rim chamfers removed the wrong volume");
    require(!result.treatment_domains[0].IsSame(result.treatment_domains[1]),
        "Separate rounded rims reused the same tool");
    for(std::size_t i=0;i<selection.size();++i) {
        require(result.source_edges[i].IsSame(selection[i])&&
                result.treatment_domains[i].IsSame(result.treatment_domains[i%2])&&
                !result.chamfer_faces[i].empty(),
            "Chamfer lost the selected rim or its source order");
        for(const auto& face:result.chamfer_faces[i]) {
            GProp_GProps properties;
            BRepGProp::SurfaceProperties(face,properties);
            const auto z=properties.CentreOfMass().Z();
            require(i%2?z>height-distance:z<distance,
                "Chamfer assigned a face from the opposite rim");
        }
    }
}

} // namespace

int main() try {
    verify_mixed_channel();
    verify_disjoint_rounded_rims();
    zima::test::verify_open_support_chamfer();
    if(std::getenv("ZIMA_VERIFY_OPEN_SUPPORT_CHAMFER"))return 0;
    zima::test::verify_closed_support_chamfer();
    if(std::getenv("ZIMA_VERIFY_CLOSED_SUPPORT_CHAMFER"))return 0;
    zima::test::verify_oblique_treatment_terminals(false);
    constexpr double box_height=40.;
    constexpr double box_volume=20.*30.*box_height;
    const auto box=BRepPrimAPI_MakeBox(20,30,box_height).Shape();
    const auto box_edges=vertical_edges(box,box_height);
    require(box_edges.size()==4,
        "Box fixture did not expose four vertical edges");
    verify_result(box,{box_edges.front()},3.,
        box_volume-.5*3.*3.*box_height,7,0.001);
    verify_result(box,box_edges,2.,
        box_volume-4.*.5*2.*2.*box_height,10,0.001);
    const auto outer_node=edges_at_point(box,{0,0,0});
    require(outer_node.size()==3,
        "Box fixture lost its three-branch outer node");
    verify_node(box,std::vector<TopoDS_Edge>(
        outer_node.begin(),outer_node.begin()+2),2.,
        "Two-branch outer ZIMA Chamfer node is invalid");
    verify_node(box,outer_node,2.,
        "Three-branch outer ZIMA Chamfer node is invalid");
    const auto stepped=staggered_boxes();
    auto shoulder_node=edges_at_point(stepped,{5,5,10});
    std::erase_if(shoulder_node,[](const auto& edge) {
        const BRepAdaptor_Curve curve(edge);
        return std::abs(curve.Value(curve.FirstParameter()).Z()-
            curve.Value(curve.LastParameter()).Z())>1.0e-9;
    });
    require(shoulder_node.size()==2,
        "Staggered-box fixture lost its two shoulder branches");
    verify_node(stepped,shoulder_node,2.,
        "Staggered-box ZIMA Chamfer shoulder node is invalid");
    {
        const std::array points{gp_Pnt(10,10,10),gp_Pnt(40,10,10),
            gp_Pnt(50,35,10),gp_Pnt(15,35,10)};
        BRepBuilderAPI_MakeWire wire;
        for(std::size_t index=0;index<points.size();++index)
            wire.Add(BRepBuilderAPI_MakeEdge(points[index],
                points[(index+1)%points.size()]).Edge());
        BRepPrimAPI_MakePrism upper(BRepBuilderAPI_MakeFace(
            wire.Wire()).Face(),gp_Vec(0,0,10),false,true);
        BRepAlgoAPI_Fuse fuse(BRepPrimAPI_MakeBox(60,60,10).Shape(),
            upper.Shape());
        fuse.Build();
        require(fuse.IsDone()&&BRepCheck_Analyzer(
                fuse.Shape(),true,true,false).IsValid(),
            "Oblique staggered fixture failed");
        auto oblique=edges_at_point(fuse.Shape(),{10,10,10});
        std::erase_if(oblique,[](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            return std::abs(curve.Value(curve.FirstParameter()).Z()-
                curve.Value(curve.LastParameter()).Z())>1.0e-9;
        });
        require(oblique.size()==2,
            "Oblique staggered fixture lost its shoulder branches");
        const auto oblique_result=zima::kernel::occt_planar_edge_chamfer(
            fuse.Shape(),oblique,2.,1.0e-7);
        require(BRepCheck_Analyzer(oblique_result.Shape(),true,true,false)
                .IsValid(),
            "Oblique perpendicular-face ZIMA Chamfer step node is invalid");
    }
    const auto wedge=triangular_prism(60.,30.,35.);
    auto angled_node=edges_at_point(wedge,{0,0,0});
    std::erase_if(angled_node,[](const auto& edge) {
        const BRepAdaptor_Curve curve(edge);
        return std::abs(curve.Value(curve.FirstParameter()).Z()-
            curve.Value(curve.LastParameter()).Z())>1.0e-9;
    });
    require(angled_node.size()==2,
        "Wedge fixture lost its two non-right node branches");
    verify_node(wedge,angled_node,2.5,
        "Non-right two-branch ZIMA Chamfer node is invalid");
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> box_edge_faces;
    TopExp::MapShapesAndAncestors(box,TopAbs_EDGE,TopAbs_FACE,
        box_edge_faces);
    const int first_edge_index=box_edge_faces.FindIndex(box_edges.front());
    require(first_edge_index!=0,
        "Box fixture lost the first edge supports");
    std::vector<TopoDS_Face> first_edge_faces;
    for(NCollection_List<TopoDS_Shape>::Iterator iterator(
            box_edge_faces.FindFromIndex(first_edge_index));
        iterator.More();iterator.Next())
        first_edge_faces.push_back(TopoDS::Face(iterator.Value()));
    require(first_edge_faces.size()==2,
        "Box fixture does not have two edge supports");
    verify_asymmetric(box,box_edges.front(),first_edge_faces.front(),
        zima::kernel::OcctPlanarEdgeChamferMode::TwoDistances,
        3.,5.,5.,box_height);
    constexpr double angle=30.*std::numbers::pi/180.;
    const double angled_distance=3.*std::tan(angle);
    verify_asymmetric(box,box_edges.front(),first_edge_faces.front(),
        zima::kernel::OcctPlanarEdgeChamferMode::DistanceAngle,
        3.,angle,angled_distance,box_height);
    // FLIP is represented by selecting the other stable support face. A must
    // remain attached to that exact face rather than to OCCT enumeration.
    verify_asymmetric(box,box_edges.front(),first_edge_faces.back(),
        zima::kernel::OcctPlanarEdgeChamferMode::DistanceAngle,
        3.,angle,angled_distance,box_height);

    for(const double sweep:{2.*std::numbers::pi,std::numbers::pi,1.5*std::numbers::pi}) {
        constexpr double radius=20.,height=30.;
        const auto cylinder=BRepPrimAPI_MakeCylinder(radius,height,sweep).Shape();
        NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> circular_edge_faces;
        TopExp::MapShapesAndAncestors(cylinder,TopAbs_EDGE,TopAbs_FACE,
            circular_edge_faces);
        TopoDS_Edge top_edge;
        for(TopExp_Explorer item(cylinder,TopAbs_EDGE);
                item.More();item.Next()) {
            const auto edge=TopoDS::Edge(item.Current());
            const BRepAdaptor_Curve curve(edge);
            if(curve.GetType()==GeomAbs_Circle&&
               std::abs(curve.Value(curve.FirstParameter()).Z()-height)<
                    1.0e-9) {
                top_edge=edge;
                break;
            }
        }
        require(!top_edge.IsNull(),
            "Circular A x B Chamfer fixture lost its top edge");
        TopoDS_Face top_face,wall_face;
        const int support_index=circular_edge_faces.FindIndex(top_edge);
        require(support_index!=0,
            "Circular A x B Chamfer fixture lost its supports");
        for(const auto& value:
                circular_edge_faces.FindFromIndex(support_index)) {
            const auto face=TopoDS::Face(value);
            const auto kind=BRepAdaptor_Surface(face,true).GetType();
            if(kind==GeomAbs_Plane)top_face=face;
            else if(kind==GeomAbs_Cylinder)wall_face=face;
        }
        require(!top_face.IsNull()&&!wall_face.IsNull(),
            "Circular A x B Chamfer fixture has invalid supports");
        const auto verify_circular=[&](const TopoDS_Face& a_face,
                double distance_a,double distance_b,
                double radial_distance,double axial_distance) {
            const std::array selection{
                zima::kernel::OcctPlanarEdgeChamferSelection{
                    top_edge,a_face}};
            const auto result=zima::kernel::occt_planar_edge_chamfer(
                cylinder,selection,
                zima::kernel::OcctPlanarEdgeChamferMode::TwoDistances,
                distance_a,distance_b,1.0e-7);
            require(BRepCheck_Analyzer(result.Shape(),true,true,false).
                        IsValid()&&result.history&&
                    result.chamfer_faces.size()==1&&
                    !result.chamfer_faces.front().empty(),
                "Circular A x B Chamfer did not produce one valid result");
            near(volume(result.Shape()),volume(cylinder)-
                    .5*sweep*axial_distance*
                        (radius*radial_distance-
                         radial_distance*radial_distance/3.),
                "Circular A x B Chamfer volume is wrong");
        };
        verify_circular(top_face,2.,5.,2.,5.);
        verify_circular(wall_face,2.,5.,5.,2.);
        if(sweep==std::numbers::pi) {
            // The second chamfer crosses the far edge of the first 1 x 1 bevel.
            // Only the material below the original end plane may be removed.
            using namespace zima::kernel;
            const auto first=occt_planar_edge_chamfer(cylinder,std::array{top_edge},1.,1.e-7);
            TopoDS_Edge rim;
            for(TopExp_Explorer it(first.Shape(),TopAbs_EDGE);it.More();it.Next()) {
                const auto edge=TopoDS::Edge(it.Current());
                const BRepAdaptor_Curve curve(edge);
                if(curve.GetType()==GeomAbs_Circle&&
                   std::abs(curve.Circle().Radius()-radius)<1.e-7&&
                   std::abs(curve.Circle().Location().Z()-height+1.)<1.e-7)rim=edge;
            }
            require(!rim.IsNull(),"Missing cone/cylinder junction");
            const double x=std::sqrt(2.);
            const double end=3.*x/(2.+x);
            const double cut=sweep*(x*(radius-x/3.)-
                .5*(end-1.)*(x-1.)*(radius-(1.+end+x)/3.));
            for(bool reversed:{false,true}) {
                if(reversed)rim.Reverse();
                const auto next=occt_planar_edge_chamfer(first.Shape(),std::array{rim},2.,1.e-7,
                    {},{},OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
                require(BRepCheck_Analyzer(next.Shape(),true,false,true).IsValid()&&
                    next.chamfer_faces.size()==1&&next.chamfer_faces.front().size()==1&&
                    BRepAdaptor_Surface(next.chamfer_faces.front().front()).GetType()==GeomAbs_Cone,
                    "Partial chamfer lost its exact conical face");
                near(volume(first.Shape())-volume(next.Shape()),cut,"Wrong partial chamfer extent");
            }
        }
    }

    const auto route_x=straight_edge_between(box,{0,0,0},{20,0,0});
    const auto route_y=straight_edge_between(box,{0,0,0},{0,30,0});
    require(!route_x.IsNull()&&!route_y.IsNull(),
        "Asymmetric Chamfer fixture lost its connected route");
    const auto supports_for=[&](const TopoDS_Edge& edge) {
        std::vector<TopoDS_Face> result;
        const int index=box_edge_faces.FindIndex(edge);
        require(index!=0,"Asymmetric Chamfer route edge has no supports");
        for(const auto& value:box_edge_faces.FindFromIndex(index))
            result.push_back(TopoDS::Face(value));
        require(result.size()==2,
            "Asymmetric Chamfer route edge is not manifold");
        return result;
    };
    const auto route_x_faces=supports_for(route_x);
    const auto route_y_faces=supports_for(route_y);
    TopoDS_Face common_route_face;
    for(const auto& first:route_x_faces)
        for(const auto& second:route_y_faces)
            if(first.IsSame(second))common_route_face=first;
    require(!common_route_face.IsNull(),
        "Connected asymmetric Chamfer route has no common support");
    const std::array forward_route{
        zima::kernel::OcctPlanarEdgeChamferSelection{
            route_x,common_route_face},
        zima::kernel::OcctPlanarEdgeChamferSelection{
            route_y,common_route_face}};
    const std::array reverse_route{
        zima::kernel::OcctPlanarEdgeChamferSelection{
            route_y,common_route_face},
        zima::kernel::OcctPlanarEdgeChamferSelection{
            route_x,common_route_face}};
    const auto bent_two_distances=
        zima::kernel::occt_planar_edge_chamfer(box,forward_route,
            zima::kernel::OcctPlanarEdgeChamferMode::TwoDistances,
            3.,5.,1.0e-7);
    const auto reversed_two_distances=
        zima::kernel::occt_planar_edge_chamfer(box,reverse_route,
            zima::kernel::OcctPlanarEdgeChamferMode::TwoDistances,
            3.,5.,1.0e-7);
    require(BRepCheck_Analyzer(bent_two_distances.Shape(),true,true,false).
                IsValid()&&bent_two_distances.chamfer_faces.size()==2&&
            std::ranges::all_of(bent_two_distances.chamfer_faces,
                [](const auto& faces){return !faces.empty();}),
        "Connected bent A x B Chamfer route is invalid");
    near(volume(bent_two_distances.Shape()),
        volume(reversed_two_distances.Shape()),
        "Connected bent A x B Chamfer depends on route order");
    near(area(bent_two_distances.Shape()),
        area(reversed_two_distances.Shape()),
        "Connected bent A x B Chamfer area depends on route order");
    const auto bent_distance_angle=
        zima::kernel::occt_planar_edge_chamfer(box,forward_route,
            zima::kernel::OcctPlanarEdgeChamferMode::DistanceAngle,
            3.,angle,1.0e-7);
    require(BRepCheck_Analyzer(bent_distance_angle.Shape(),true,true,false).
                IsValid()&&bent_distance_angle.chamfer_faces.size()==2,
        "Connected bent A + angle Chamfer route is invalid");

    const auto disconnected_edge=straight_edge_between(box,
        {20,30,0},{20,30,box_height});
    const auto disconnected_faces=supports_for(disconnected_edge);
    bool disconnected_rejected=false;
    try {
        const std::array disconnected{
            zima::kernel::OcctPlanarEdgeChamferSelection{
                route_x,common_route_face},
            zima::kernel::OcctPlanarEdgeChamferSelection{
                disconnected_edge,disconnected_faces.front()}};
        static_cast<void>(zima::kernel::occt_planar_edge_chamfer(
            box,disconnected,
            zima::kernel::OcctPlanarEdgeChamferMode::TwoDistances,
            3.,5.,1.0e-7));
    } catch(const std::invalid_argument&) {
        disconnected_rejected=true;
    }
    require(disconnected_rejected,
        "A x B Chamfer accepted disconnected route members");

    {
        // A preceding Fillet replaces one sharp corner of the top perimeter
        // by a circular member.  Chamfering that tangent line-arc-line route
        // is one continuous sweep, not three independent straight prisms.
        constexpr double length=120.,width=80.,height=30.,fillet_radius=3.;
        const auto sharp=BRepPrimAPI_MakeBox(length,width,height).Shape();
        const auto vertical=vertical_edges(sharp,height);
        const auto corner=std::ranges::find_if(vertical,
            [](const auto& edge) {
                TopoDS_Vertex first,last;
                TopExp::Vertices(edge,first,last,true);
                const auto point=BRep_Tool::Pnt(first);
                return std::abs(point.X())<=1.0e-9&&
                    std::abs(point.Y())<=1.0e-9;
            });
        require(corner!=vertical.end(),
            "Curved Chamfer fixture lost its sharp vertical corner");
        BRepFilletAPI_MakeFillet round(sharp);
        round.Add(fillet_radius,*corner);
        round.Build();
        require(round.IsDone()&&!round.Shape().IsNull()&&
                BRepCheck_Analyzer(round.Shape(),true,true,false).IsValid(),
            "Curved Chamfer fixture Fillet failed");

        TopoDS_Edge arc;
        for(TopExp_Explorer item(round.Shape(),TopAbs_EDGE);
                item.More();item.Next()) {
            const auto edge=TopoDS::Edge(item.Current());
            const BRepAdaptor_Curve curve(edge);
            if(curve.GetType()!=GeomAbs_Circle)continue;
            TopoDS_Vertex first,last;
            TopExp::Vertices(edge,first,last,true);
            if(!first.IsNull()&&!last.IsNull()&&
               std::abs(BRep_Tool::Pnt(first).Z()-height)<=1.0e-7&&
               std::abs(BRep_Tool::Pnt(last).Z()-height)<=1.0e-7) {
                require(arc.IsNull()||arc.IsSame(edge),
                    "Curved Chamfer fixture has an ambiguous top arc");
                arc=edge;
            }
        }
        require(!arc.IsNull(),
            "Curved Chamfer fixture lost its top circular route member");
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> arc_vertices;
        TopExp::MapShapes(arc,TopAbs_VERTEX,arc_vertices);
        std::vector<TopoDS_Edge> route;
        for(TopExp_Explorer item(round.Shape(),TopAbs_EDGE);
                item.More();item.Next()) {
            const auto edge=TopoDS::Edge(item.Current());
            const BRepAdaptor_Curve curve(edge);
            if(edge.IsSame(arc)||curve.GetType()!=GeomAbs_Line)continue;
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> vertices;
            TopExp::MapShapes(edge,TopAbs_VERTEX,vertices);
            const bool shares_arc=std::ranges::any_of(
                std::views::iota(1,vertices.Extent()+1),[&](int index) {
                    return arc_vertices.Contains(vertices.FindKey(index));
                });
            const bool on_top=std::ranges::all_of(
                std::views::iota(1,vertices.Extent()+1),[&](int index) {
                    return std::abs(BRep_Tool::Pnt(TopoDS::Vertex(
                        vertices.FindKey(index))).Z()-height)<=1.0e-7;
                });
            if(shares_arc&&on_top&&std::ranges::none_of(route,
                    [&](const auto& current){return current.IsSame(edge);}))
                route.push_back(edge);
        }
        require(route.size()==2,
            "Curved Chamfer fixture lost its two tangent line members");
        const std::array selected_lines{route[0],route[1]};
        route.insert(route.begin()+1,arc);
        const auto curved=zima::kernel::occt_planar_edge_chamfer(
            round.Shape(),route,2.,1.0e-7);
        require(BRepCheck_Analyzer(curved.Shape(),true,true,false).IsValid()&&
                curved.chamfer_faces.size()==route.size()&&
                std::ranges::all_of(curved.chamfer_faces,
                    [](const auto& faces){return !faces.empty();}),
            "Tangent line-arc-line ZIMA Chamfer route is invalid");
        const auto curved_automatic=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,2.,
                1.0e-7,{}, {},zima::kernel::OcctPlanarEdgeEndMode::
                    AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(curved_automatic.Shape(),true,true,false).
                    IsValid()&&
                curved_automatic.chamfer_faces.size()==route.size()&&
                std::ranges::all_of(curved_automatic.chamfer_faces,
                    [](const auto& faces){return !faces.empty();}),
            "Automatic tangent line-arc-line ZIMA Chamfer route is invalid");
        near(volume(curved.Shape()),volume(curved_automatic.Shape()),
            "Automatic tangent line-arc-line ZIMA Chamfer changed volume");
        near(area(curved.Shape()),area(curved_automatic.Shape()),
            "Automatic tangent line-arc-line ZIMA Chamfer changed area");
        std::vector<zima::kernel::OcctPlanarEdgeEndFaces> chosen_ends(
            route.size());
        TopoDS_Vertex cap_first,cap_last;
        TopExp::Vertices(route.front(),cap_first,cap_last,false);
        const bool cap_at_first=!arc_vertices.Contains(cap_first);
        const auto cap_point=BRep_Tool::Pnt(cap_at_first?cap_first:cap_last);
        const gp_Dir cap_normal(1.,1.,-1.);
        auto& chosen_cap=cap_at_first?chosen_ends.front().first:
            chosen_ends.front().last;
        chosen_cap=BRepBuilderAPI_MakeFace(gp_Pln(cap_point,cap_normal)).Face();
        const auto explicitly_trimmed=zima::kernel::occt_planar_edge_chamfer(
            round.Shape(),route,2.,1.0e-7,chosen_ends,{},
            zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(explicitly_trimmed.Shape(),true,true,
                    false).IsValid(),
            "Explicit cut split an otherwise continuous Chamfer route");
        // The two offset corners of a 2 mm triangular section each move
        // 2 mm inward. The volume retained by the oblique cut is integral
        // (0 + 2 + 2) / 3 times the section area of 2 square millimeters.
        near(volume(explicitly_trimmed.Shape())-volume(curved.Shape()),
            8./3.,"The selected endpoint plane did not trim the actual sweep");
        const auto collapsed_round=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,4.,
                1.0e-7,{}, {},zima::kernel::OcctPlanarEdgeEndMode::
                    AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(collapsed_round.Shape(),true,true,false).
                    IsValid()&&
                collapsed_round.chamfer_faces.size()==route.size()&&
                std::ranges::all_of(collapsed_round.chamfer_faces,
                    [](const auto& faces){return !faces.empty();}),
            "Chamfer beyond a preceding Fillet radius is invalid");
        require(volume(collapsed_round.Shape())<volume(round.Shape()),
            "Chamfer beyond a preceding Fillet radius removed no material");
        const std::array sharp_top_route{
            straight_edge_between(sharp,{0,0,height},{length,0,height}),
            straight_edge_between(sharp,{0,0,height},{0,width,height})};
        require(std::ranges::none_of(sharp_top_route,
                [](const auto& edge){return edge.IsNull();}),
            "Collapsed-round reference lost its two sharp top edges");
        const auto sharp_chamfer=
            zima::kernel::occt_planar_edge_chamfer(
                sharp,sharp_top_route,4.,1.0e-7,{}, {},
                zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
        BRepAlgoAPI_Common collapsed_reference(
            round.Shape(),sharp_chamfer.Shape());
        collapsed_reference.SetNonDestructive(true);
        collapsed_reference.SetRunParallel(false);
        collapsed_reference.SetFuzzyValue(1.0e-7);
        collapsed_reference.Build();
        require(collapsed_reference.IsDone()&&
                !collapsed_reference.Shape().IsNull()&&
                BRepCheck_Analyzer(collapsed_reference.Shape(),true,true,
                    false).IsValid(),
            "Collapsed-round sharp-corner reference is invalid");
        near(volume(collapsed_round.Shape()),
            volume(collapsed_reference.Shape()),
            "Chamfer beyond a preceding Fillet retained its old rounded post");
        near(area(collapsed_round.Shape()),area(collapsed_reference.Shape()),
            "Chamfer beyond a preceding Fillet retained a visible old-radius boundary");
        const auto collapsed_from_original_lines=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),
                selected_lines,4.,1.0e-7,{}, {},
                zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(collapsed_from_original_lines.Shape(),
                    true,true,false).IsValid()&&
                collapsed_from_original_lines.chamfer_faces.size()==
                    selected_lines.size(),
            "Two original edges around a preceding Fillet produced an invalid Chamfer");
        near(volume(collapsed_from_original_lines.Shape()),
            volume(collapsed_reference.Shape()),
            "Two original Chamfer edges retained the omitted old rounded post");
        near(area(collapsed_from_original_lines.Shape()),
            area(collapsed_reference.Shape()),
            "Two original Chamfer edges retained the omitted old-radius boundary");
        const auto threshold_round=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,
                fillet_radius,1.0e-7,{}, {},
                zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(threshold_round.Shape(),true,true,false).
                    IsValid()&&
                threshold_round.chamfer_faces.size()==route.size()&&
                std::ranges::all_of(threshold_round.chamfer_faces,
                    [](const auto& faces){return !faces.empty();}),
            "Chamfer exactly equal to a preceding Fillet radius is invalid");
        require(volume(threshold_round.Shape())<volume(round.Shape()),
            "Chamfer exactly equal to a preceding Fillet radius removed no material");
        std::reverse(route.begin(),route.end());
        const auto curved_reversed=zima::kernel::occt_planar_edge_chamfer(
            round.Shape(),route,2.,1.0e-7);
        require(BRepCheck_Analyzer(curved_reversed.Shape(),true,true,false).
                    IsValid(),
            "Reversed tangent line-arc-line ZIMA Chamfer route is invalid");
        near(volume(curved.Shape()),volume(curved_reversed.Shape()),
            "Tangent line-arc-line ZIMA Chamfer depends on selection order");
        near(area(curved.Shape()),area(curved_reversed.Shape()),
            "Tangent line-arc-line ZIMA Chamfer area depends on selection order");
        const auto collapsed_round_reversed=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,4.,
                1.0e-7,{}, {},zima::kernel::OcctPlanarEdgeEndMode::
                    AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(collapsed_round_reversed.Shape(),true,true,
                    false).IsValid(),
            "Reversed Chamfer beyond a preceding Fillet radius is invalid");
        near(volume(collapsed_round.Shape()),
            volume(collapsed_round_reversed.Shape()),
            "Collapsed-round Chamfer depends on selection order");
        near(area(collapsed_round.Shape()),area(collapsed_round_reversed.Shape()),
            "Collapsed-round Chamfer area depends on selection order");
        const auto threshold_round_reversed=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,
                fillet_radius,1.0e-7,{}, {},
                zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(threshold_round_reversed.Shape(),true,true,
                    false).IsValid(),
            "Reversed threshold-radius Chamfer is invalid");
        near(volume(threshold_round.Shape()),
            volume(threshold_round_reversed.Shape()),
            "Threshold-radius Chamfer depends on selection order");
        near(area(threshold_round.Shape()),
            area(threshold_round_reversed.Shape()),
            "Threshold-radius Chamfer area depends on selection order");
    }

    {
        // The virtual-corner reconstruction must use the tangent-line
        // intersection itself; it must not assume that the rounded corner is
        // rectangular.
        constexpr double height=30.,fillet_radius=3.;
        const auto sharp=triangular_prism(60.,80.,height);
        const auto vertical=vertical_edges(sharp,height);
        const auto corner=std::ranges::find_if(vertical,
            [](const auto& edge) {
                TopoDS_Vertex first,last;
                TopExp::Vertices(edge,first,last,true);
                const auto point=BRep_Tool::Pnt(first);
                return std::abs(point.X())<=1.0e-9&&
                    std::abs(point.Y())<=1.0e-9;
            });
        require(corner!=vertical.end(),
            "Angled curved Chamfer fixture lost its vertical corner");
        BRepFilletAPI_MakeFillet round(sharp);
        round.Add(fillet_radius,*corner);
        round.Build();
        require(round.IsDone()&&!round.Shape().IsNull()&&
                BRepCheck_Analyzer(round.Shape(),true,true,false).IsValid(),
            "Angled curved Chamfer fixture Fillet failed");

        TopoDS_Edge arc;
        for(TopExp_Explorer item(round.Shape(),TopAbs_EDGE);
                item.More();item.Next()) {
            const auto edge=TopoDS::Edge(item.Current());
            const BRepAdaptor_Curve curve(edge);
            if(curve.GetType()!=GeomAbs_Circle)continue;
            TopoDS_Vertex first,last;
            TopExp::Vertices(edge,first,last,true);
            if(!first.IsNull()&&!last.IsNull()&&
               std::abs(BRep_Tool::Pnt(first).Z()-height)<=1.0e-7&&
               std::abs(BRep_Tool::Pnt(last).Z()-height)<=1.0e-7) {
                require(arc.IsNull()||arc.IsSame(edge),
                    "Angled curved Chamfer fixture has an ambiguous top arc");
                arc=edge;
            }
        }
        require(!arc.IsNull(),
            "Angled curved Chamfer fixture lost its top arc");
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> arc_vertices;
        TopExp::MapShapes(arc,TopAbs_VERTEX,arc_vertices);
        std::vector<TopoDS_Edge> route;
        for(TopExp_Explorer item(round.Shape(),TopAbs_EDGE);
                item.More();item.Next()) {
            const auto edge=TopoDS::Edge(item.Current());
            const BRepAdaptor_Curve curve(edge);
            if(edge.IsSame(arc)||curve.GetType()!=GeomAbs_Line)continue;
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> vertices;
            TopExp::MapShapes(edge,TopAbs_VERTEX,vertices);
            const bool shares_arc=std::ranges::any_of(
                std::views::iota(1,vertices.Extent()+1),[&](int index) {
                    return arc_vertices.Contains(vertices.FindKey(index));
                });
            const bool on_top=std::ranges::all_of(
                std::views::iota(1,vertices.Extent()+1),[&](int index) {
                    return std::abs(BRep_Tool::Pnt(TopoDS::Vertex(
                        vertices.FindKey(index))).Z()-height)<=1.0e-7;
                });
            if(shares_arc&&on_top&&std::ranges::none_of(route,
                    [&](const auto& current){return current.IsSame(edge);}))
                route.push_back(edge);
        }
        require(route.size()==2,
            "Angled curved Chamfer fixture lost its tangent lines");
        route.insert(route.begin()+1,arc);
        const auto collapsed_round=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,4.,
                1.0e-7,{}, {},zima::kernel::OcctPlanarEdgeEndMode::
                    AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(collapsed_round.Shape(),true,true,false).
                    IsValid()&&
                collapsed_round.chamfer_faces.size()==route.size()&&
                std::ranges::all_of(collapsed_round.chamfer_faces,
                    [](const auto& faces){return !faces.empty();}),
            "Non-right Chamfer beyond a preceding Fillet radius is invalid");
        require(volume(collapsed_round.Shape())<volume(round.Shape()),
            "Non-right collapsed-round Chamfer removed no material");
        std::reverse(route.begin(),route.end());
        const auto reversed=
            zima::kernel::occt_planar_edge_chamfer(round.Shape(),route,4.,
                1.0e-7,{}, {},zima::kernel::OcctPlanarEdgeEndMode::
                    AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(reversed.Shape(),true,true,false).IsValid(),
            "Reversed non-right collapsed-round Chamfer is invalid");
        near(volume(collapsed_round.Shape()),volume(reversed.Shape()),
            "Non-right collapsed-round Chamfer depends on selection order");
        near(area(collapsed_round.Shape()),area(reversed.Shape()),
            "Non-right collapsed-round Chamfer area depends on selection order");
    }

    constexpr double concave_height=25.;
    const auto concave=concave_prism(concave_height);
    const auto concave_edges=vertical_edges(concave,concave_height);
    const auto inside=std::ranges::find_if(concave_edges,
        [](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto point=curve.Value(curve.FirstParameter());
            return std::abs(point.X()-10.)<1.0e-9&&
                std::abs(point.Y()-10.)<1.0e-9;
        });
    require(inside!=concave_edges.end(),
        "Concave prism fixture lost its internal edge");
    verify_result(concave,{*inside},3.,
        volume(concave)+.5*3.*3.*concave_height,9,0.001);
    const auto outside=std::ranges::find_if(concave_edges,
        [](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto point=curve.Value(curve.FirstParameter());
            return std::abs(point.X())<1.0e-9&&
                std::abs(point.Y())<1.0e-9;
        });
    require(outside!=concave_edges.end(),
        "Concave prism fixture lost its external edge");
    verify_result(concave,{*outside,*inside},3.,volume(concave),10,0.001);
    verify_result(concave,{*inside,*outside},3.,volume(concave),10,0.001);
    const auto pocket=blind_pocket();
    const auto inner_node=edges_at_point(pocket,{9,9,18});
    require(inner_node.size()==3,
        "Concave fixture lost its three-branch inner node");
    verify_node(pocket,std::vector<TopoDS_Edge>(
        inner_node.begin(),inner_node.begin()+2),2.,
        "Two-branch inner ZIMA Chamfer node is invalid");
    verify_node(pocket,inner_node,2.,
        "Three-branch inner ZIMA Chamfer node is invalid");
    const auto through=through_notch();
    const auto through_node=edges_at_point(through,{0,9,9});
    require(through_node.size()==3,
        "Through-notch fixture lost its mouth node");
    const auto through_edge=std::ranges::find_if(through_node,
        [](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto first=curve.Value(curve.FirstParameter());
            const auto last=curve.Value(curve.LastParameter());
            return std::abs(first.X()-last.X())>29.;
        });
    require(through_edge!=through_node.end(),
        "Through-notch fixture lost its through edge");
    verify_node(through,{*through_edge},2.,
        "Through-notch ZIMA Chamfer terminal is invalid");
    const auto side_pocket=side_reaching_pocket();
    const auto side_node=edges_at_point(side_pocket,{9,0,18});
    require(side_node.size()==3,
        "Side-reaching pocket fixture lost its mouth node");
    const auto side_edge=std::ranges::find_if(side_node,
        [](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto first=curve.Value(curve.FirstParameter());
            const auto last=curve.Value(curve.LastParameter());
            return std::abs(first.Y()-last.Y())>20.;
        });
    require(side_edge!=side_node.end(),
        "Side-reaching pocket fixture lost its depth edge");
    verify_node(side_pocket,{*side_edge},2.,
        "Side-reaching pocket ZIMA Chamfer terminal is invalid");

    {
        const auto fixture=angled_end_fixture();
        const std::array edges{fixture.edge};
        const std::array ends{fixture.ends};
        const auto result=zima::kernel::occt_planar_edge_chamfer(
            fixture.shape,edges,2.,1.0e-7,ends);
        require(BRepCheck_Analyzer(result.Shape(),true,true,false).IsValid()&&
                result.chamfer_faces.size()==1&&
                !result.chamfer_faces.front().empty(),
            "Custom planar Chamfer did not trim a valid angled end");
    }

    {
        // A route can end on a curved Body envelope. The common ZIMA end
        // contract must extend the straight Chamfer profile and clip it by
        // that exact surface, just as it does for a Fillet profile.
        const auto cylinder_envelope=
            BRepPrimAPI_MakeCylinder(100.,100.).Shape();
        BRepAlgoAPI_Fuse split_cylinder(
            BRepPrimAPI_MakeCylinder(100.,50.).Shape(),
            BRepPrimAPI_MakeCylinder(
                gp_Ax2(gp_Pnt(0.,0.,50.),gp_Dir(0.,0.,1.)),
                100.,50.).Shape());
        split_cylinder.SetNonDestructive(true);
        split_cylinder.Build();
        require(split_cylinder.IsDone()&&
                BRepCheck_Analyzer(split_cylinder.Shape(),true,true,
                    false).IsValid(),
            "Split cylindrical Chamfer envelope fixture failed");
        BRepAlgoAPI_Cut notched_cylinder(split_cylinder.Shape(),
            BRepPrimAPI_MakeBox(gp_Pnt(-10.,0.,50.),
                gp_Pnt(10.,120.,110.)).Shape());
        notched_cylinder.SetNonDestructive(true);
        notched_cylinder.Build();
        require(notched_cylinder.IsDone()&&
                BRepCheck_Analyzer(notched_cylinder.Shape(),true,true,
                    false).IsValid(),
            "Split cylindrical Chamfer terminal fixture failed");
        const double circle_end=std::sqrt(100.*100.-10.*10.);
        const auto cylinder_route=straight_edge_between(
            notched_cylinder.Shape(),{-10.,0.,50.},
            {-10.,circle_end,50.},1.0e-6);
        require(!cylinder_route.IsNull(),
            "Split cylindrical terminal lost its Chamfer route edge");
        const auto planar_support=[](const TopoDS_Shape& shape,
                const TopoDS_Edge& edge) {
            NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> edge_faces;
            TopExp::MapShapesAndAncestors(shape,TopAbs_EDGE,TopAbs_FACE,
                edge_faces);
            const int index=edge_faces.FindIndex(edge);
            if(!index)throw std::runtime_error(
                "Chamfer terminal route has no supports");
            for(const auto& value:edge_faces.FindFromIndex(index)) {
                const auto face=TopoDS::Face(value);
                if(BRepAdaptor_Surface(face,true).GetType()==GeomAbs_Plane)
                    return face;
            }
            throw std::runtime_error(
                "Chamfer terminal route has no planar A support");
        };
        const auto terminal_result=[&](const TopoDS_Shape& shape,
                const TopoDS_Edge& edge,
                zima::kernel::OcctPlanarEdgeChamferMode mode,
                double secondary,
                zima::kernel::OcctPlanarEdgeEndMode ends) {
            const std::array selection{
                zima::kernel::OcctPlanarEdgeChamferSelection{edge,
                    mode==zima::kernel::OcctPlanarEdgeChamferMode::
                            EqualDistance
                        ?TopoDS_Face{}:planar_support(shape,edge)}};
            return zima::kernel::occt_planar_edge_chamfer(shape,selection,
                mode,8.,secondary,1.0e-7,{},{},ends);
        };
        const std::array terminal_modes{
            std::pair{zima::kernel::OcctPlanarEdgeChamferMode::EqualDistance,
                8.},
            std::pair{zima::kernel::OcctPlanarEdgeChamferMode::TwoDistances,
                5.},
            std::pair{zima::kernel::OcctPlanarEdgeChamferMode::DistanceAngle,
                30.*std::numbers::pi/180.}};
        for(const auto [mode,secondary]:terminal_modes) {
            const auto perpendicular=terminal_result(notched_cylinder.Shape(),
                cylinder_route,mode,secondary,
                zima::kernel::OcctPlanarEdgeEndMode::Perpendicular);
            const auto automatic=terminal_result(notched_cylinder.Shape(),
                cylinder_route,mode,secondary,
                zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
            require(BRepCheck_Analyzer(automatic.Shape(),true,true,false).
                        IsValid()&&automatic.chamfer_faces.size()==1&&
                    !automatic.chamfer_faces.front().empty()&&
                    volume(automatic.Shape())>
                        volume(perpendicular.Shape())+1.0e-6,
                "Automatic Chamfer mode did not reach its curved terminal");
            BRepAlgoAPI_Cut outside(automatic.Shape(),cylinder_envelope);
            outside.SetNonDestructive(true);
            outside.Build();
            require(outside.IsDone()&&volume(outside.Shape())<=1.0e-6,
                "Chamfer mode escaped its curved Body terminal");
        }

        BRepAlgoAPI_Common convex_cylinder_terminal(cylinder_envelope,
            BRepPrimAPI_MakeBox(gp_Pnt(-10.,0.,50.),
                gp_Pnt(10.,120.,100.)).Shape());
        convex_cylinder_terminal.SetNonDestructive(true);
        convex_cylinder_terminal.Build();
        require(convex_cylinder_terminal.IsDone()&&
                BRepCheck_Analyzer(convex_cylinder_terminal.Shape(),true,
                    true,false).IsValid(),
            "Subtractive cylindrical Chamfer terminal fixture failed");
        const auto convex_route=straight_edge_between(
            convex_cylinder_terminal.Shape(),{-10.,0.,50.},
            {-10.,circle_end,50.},1.0e-6);
        require(!convex_route.IsNull(),
            "Subtractive cylindrical terminal lost its Chamfer route edge");
        for(const auto [mode,secondary]:terminal_modes) {
            const auto convex_flat=terminal_result(
                convex_cylinder_terminal.Shape(),convex_route,mode,secondary,
                zima::kernel::OcctPlanarEdgeEndMode::Perpendicular);
            const auto convex_automatic=terminal_result(
                convex_cylinder_terminal.Shape(),convex_route,mode,secondary,
                zima::kernel::OcctPlanarEdgeEndMode::AutomaticBodyEnvelope);
            require(BRepCheck_Analyzer(convex_automatic.Shape(),true,true,
                        false).IsValid()&&
                    convex_automatic.chamfer_faces.size()==1&&
                    !convex_automatic.chamfer_faces.front().empty()&&
                    volume(convex_automatic.Shape())<
                        volume(convex_flat.Shape())-1.0e-6,
                "Subtractive Chamfer mode did not stop on its cylindrical Body envelope");
        }
    }

    std::cout<<"Custom planar edge Chamfer: convex/concave A x A, tangent line-arc-line routes, inner/outer two/three-branch and staggered-step nodes, through-notch and side-pocket terminals, mixed CUT/FUSE order, A x B, A + angle, FLIP, batch, perpendicular/angled/curved ends and exact ancestry checks passed\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
