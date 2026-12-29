#include <zima/kernel/occt_planar_edge_fillet.hpp>
#include "edge_treatment_terminal_fixture.hpp"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepCheck_Result.hxx>
#include <BRepLib_CheckCurveOnSurface.hxx>
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <sstream>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeWedge.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_BSplineCurve.hxx>
#include <GeomLProp_SLProps.hxx>
#include <BRepTools.hxx>
#include <gp_Circ.hxx>
#include <gp_Elips.hxx>
#include <NCollection_Array1.hxx>
#include <gp_Pnt.hxx>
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

bool shares_endpoint(const TopoDS_Edge& first,const TopoDS_Edge& second) {
    TopoDS_Vertex first_a,first_b,second_a,second_b;
    TopExp::Vertices(first,first_a,first_b);
    TopExp::Vertices(second,second_a,second_b);
    return first_a.IsSame(second_a)||first_a.IsSame(second_b)||
        first_b.IsSame(second_a)||first_b.IsSame(second_b);
}

void verify_tangent_boss_terminals() {
    using namespace zima::kernel;
    const auto boss0=BRepPrimAPI_MakeCylinder(20.,25.).Shape();
    const auto boss1=BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(0,80,0),gp_Dir(0,0,1)),20.,25.).Shape();
    const auto notch=BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(-30,40,0),gp_Dir(0,0,1),gp_Dir(-1,0,0)),30.,10.).Shape();
    BRepAlgoAPI_Cut rib(BRepPrimAPI_MakeBox(gp_Pnt(-12,16,0),52.,48.,10.).Shape(),notch);
    BRepAlgoAPI_Fuse first(rib.Shape(),boss0),joined(first.Shape(),boss1);
    joined.SimplifyResult();
    const auto input=joined.Shape();
    require(BRepCheck_Analyzer(input).IsValid(),"Tangent boss fixture is invalid");
    TopoDS_Edge route;
    for(TopExp_Explorer item(input,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());const BRepAdaptor_Curve c(edge);
        if(c.GetType()==GeomAbs_Circle&&std::abs(c.Circle().Radius()-30.)<1.e-7&&
                std::abs(c.Value(c.FirstParameter()).Z()-10.)<1.e-7&&
                std::abs(c.Value(c.FirstParameter()).X()+12.)<1.e-7&&
                std::abs(c.Value(c.LastParameter()).X()+12.)<1.e-7)route=edge;
    }
    require(!route.IsNull(),"Tangent boss fixture lost the rib edge");
    for(const bool reversed:{false,true})for(const double radius:{1.,3.,5.}) {
        std::cerr<<"tangent-boss radius="<<radius<<" reverse="<<reversed<<'\n';
        auto edge=route;if(reversed)edge.Reverse();
        const auto result=occt_planar_edge_fillet(input,std::array{edge},radius,1.e-7,{},
            OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope).shape;
        const auto flat=occt_planar_edge_fillet(input,std::array{edge},radius,1.e-7).shape;
        require(BRepCheck_Analyzer(result).IsValid(),"Tangent boss end trim is invalid");
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> solids;
        TopExp::MapShapes(result,TopAbs_SOLID,solids);
        require(solids.Extent()==1,"Tangent boss Fillet split its solid");
        for(TopExp_Explorer shell(result,TopAbs_SHELL);shell.More();shell.Next())
            require(BRep_Tool::IsClosed(shell.Current()),"Tangent boss Fillet left an open shell");
        BRepAlgoAPI_Cut removed(input,result);
        require(removed.IsDone()&&volume(removed.Shape())>1.e-4,
            "Tangent boss Fillet removed no rib material");
        for(const auto& boss:{boss0,boss1}) {
            BRepAlgoAPI_Common forbidden(removed.Shape(),boss);
            require(forbidden.IsDone()&&volume(forbidden.Shape())<1.e-6,
                "Tangent boss Fillet cut beyond its cylindrical terminal");
        }
        require(std::abs(volume(result)-volume(flat))>1.e-4,
            "Tangent boss Cut silently retained the perpendicular NoCut end");
    }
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
           std::abs(std::abs(first.Z()-last.Z())-height)<1.0e-9)
            if(std::ranges::none_of(result,[&](const auto& current) {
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
        const gp_Pnt& first,const gp_Pnt& second,double tolerance=1.0e-7) {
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

TopoDS_Edge circular_edge_between(const TopoDS_Shape& shape,
        const gp_Pnt& first,const gp_Pnt& second,double radius,
        double tolerance=1.0e-7) {
    for(TopExp_Explorer item(shape,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        if(curve.GetType()!=GeomAbs_Circle||
           std::abs(curve.Circle().Radius()-radius)>tolerance)
            continue;
        const auto a=curve.Value(curve.FirstParameter());
        const auto b=curve.Value(curve.LastParameter());
        if((a.Distance(first)<=tolerance&&b.Distance(second)<=tolerance)||
           (a.Distance(second)<=tolerance&&b.Distance(first)<=tolerance))
            return edge;
    }
    return {};
}

template<class Predicate>
std::vector<TopoDS_Edge> edge_path_with_count(const TopoDS_Shape& shape,
        const gp_Pnt& start,const gp_Pnt& finish,std::size_t count,
        Predicate accepts,double tolerance=1.0e-6) {
    std::vector<TopoDS_Edge> candidates;
    for(TopExp_Explorer item(shape,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        if(!accepts(edge)||std::ranges::any_of(candidates,
                [&](const auto& current){return current.IsSame(edge);}))
            continue;
        candidates.push_back(edge);
    }
    std::vector<TopoDS_Edge> path;
    const auto search=[&](auto&& self,const TopoDS_Vertex& current,
            std::size_t depth)->bool {
        if(depth==count)
            return BRep_Tool::Pnt(current).Distance(finish)<=tolerance;
        for(const auto& edge:candidates) {
            if(std::ranges::any_of(path,[&](const auto& used) {
                    return used.IsSame(edge);
                }))continue;
            TopoDS_Vertex first,last;
            TopExp::Vertices(edge,first,last);
            TopoDS_Vertex next;
            if(first.IsSame(current))next=last;
            else if(last.IsSame(current))next=first;
            else continue;
            path.push_back(edge);
            if(self(self,next,depth+1))return true;
            path.pop_back();
        }
        return false;
    };
    for(const auto& edge:candidates) {
        TopoDS_Vertex first,last;
        TopExp::Vertices(edge,first,last);
        for(const auto& vertex:{first,last})
            if(BRep_Tool::Pnt(vertex).Distance(start)<=tolerance&&
                    search(search,vertex,0))
                return path;
    }
    return {};
}

TopoDS_Shape stacked_cylindrical_segment(double radius,double half_width,
        double chord_depth,double level_height) {
    const gp_Pnt upper_left(-half_width,0.,level_height);
    const gp_Pnt upper_right(half_width,0.,level_height);
    const gp_Pnt lower_right(half_width,-chord_depth,level_height);
    const gp_Pnt lower_left(-half_width,-chord_depth,level_height);
    const gp_Circ circle(gp_Ax2(gp_Pnt(0.,0.,level_height),
        gp_Dir(0.,0.,1.)),radius);
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(upper_left,upper_right).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(upper_right,lower_right).Edge());
    wire.Add(TopoDS::Edge(BRepBuilderAPI_MakeEdge(circle,
        std::atan2(-chord_depth,-half_width),
        std::atan2(-chord_depth,half_width)).Edge().Reversed()));
    wire.Add(BRepBuilderAPI_MakeEdge(lower_left,upper_left).Edge());
    require(wire.IsDone(),"Stacked cylindrical segment wire failed");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    require(face.IsDone(),"Stacked cylindrical segment face failed");
    BRepPrimAPI_MakePrism upper(face.Face(),gp_Vec(0.,0.,level_height),
        false,true);
    upper.Build();
    require(upper.IsDone(),"Stacked cylindrical segment prism failed");
    BRepAlgoAPI_Fuse fuse(BRepPrimAPI_MakeCylinder(radius,level_height).
        Shape(),upper.Shape());
    fuse.SetNonDestructive(true);
    fuse.SetFuzzyValue(1.0e-7);
    fuse.Build();
    require(fuse.IsDone()&&!fuse.Shape().IsNull()&&
            BRepCheck_Analyzer(fuse.Shape(),true,true,false).IsValid(),
        "Stacked cylindrical segment fixture failed");
    return fuse.Shape();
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

TopoDS_Shape polygon_prism(const std::vector<gp_Pnt>& points,
        double height,const char* message) {
    require(points.size()>=3,message);
    BRepBuilderAPI_MakeWire wire;
    for(std::size_t index=0;index<points.size();++index)
        wire.Add(BRepBuilderAPI_MakeEdge(points[index],
            points[(index+1)%points.size()]).Edge());
    require(wire.IsDone(),message);
    BRepBuilderAPI_MakeFace face(wire.Wire());
    require(face.IsDone(),message);
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,height),false,true);
    prism.Build();
    require(prism.IsDone()&&!prism.Shape().IsNull()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        message);
    return prism.Shape();
}

TopoDS_Shape split_outer_prism() {
    return polygon_prism({{0,0,0},{10,0,0},{20,0,0},{20,30,0},
        {0,30,0}},40,
        "Split outer prism fixture failed");
}

TopoDS_Shape split_blind_pocket() {
    const auto tool=polygon_prism({{9,9,18},{15,9,18},{21,9,18},
        {21,21,18},{9,21,18}},13,
        "Split blind-pocket tool fixture failed");
    BRepAlgoAPI_Cut cut(BRepPrimAPI_MakeBox(30,30,30).Shape(),tool);
    cut.SetNonDestructive(true);
    cut.Build();
    require(cut.IsDone()&&!cut.Shape().IsNull()&&
            BRepCheck_Analyzer(cut.Shape(),true,true,false).IsValid(),
        "Split blind-pocket fixture failed");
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

TopoDS_Shape reference_fillet(const TopoDS_Shape& input,
    const std::vector<TopoDS_Edge>& edges,double radius);

void verify_node(const TopoDS_Shape& input,
        std::vector<TopoDS_Edge> edges,double radius,
        const char* message,bool compare_reference=false) {
    std::vector<std::size_t> routes(edges.size(),1);
    const auto custom=zima::kernel::occt_planar_edge_fillet(
        input,edges,radius,1.0e-7,{},
        zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,routes);
    require(custom.history&&
            BRepCheck_Analyzer(custom.shape,true,true,false).IsValid()&&
            custom.fillet_faces.size()==edges.size()&&
            std::ranges::all_of(custom.fillet_faces,
                [](const auto& faces) {return !faces.empty();}),message);
    if(edges.size()==3)for(std::size_t index=0;index<edges.size();++index) {
        const bool spherical=std::ranges::any_of(
            custom.fillet_faces[index],[](const auto& face) {
                return BRepAdaptor_Surface(face,true).GetType()==
                    GeomAbs_Sphere;
            });
        const bool generated_sphere=std::ranges::any_of(
            custom.Generated(edges[index]),[](const auto& shape) {
                return shape.ShapeType()==TopAbs_FACE&&
                    BRepAdaptor_Surface(TopoDS::Face(shape),true).
                        GetType()==GeomAbs_Sphere;
            });
        require(spherical&&generated_sphere,
            "Three-branch ZIMA Fillet node lost spherical face ancestry");
    }
    std::reverse(edges.begin(),edges.end());
    const auto reversed=zima::kernel::occt_planar_edge_fillet(
        input,edges,radius,1.0e-7,{},
        zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,routes);
    require(BRepCheck_Analyzer(reversed.shape,true,true,false).IsValid(),
        "Reordered ZIMA Fillet node is invalid");
    near(volume(reversed.shape),volume(custom.shape),
        "ZIMA Fillet node volume depends on selection order");
    near(area(reversed.shape),area(custom.shape),
        "ZIMA Fillet node area depends on selection order");
    if(edges.size()==2) {
        NCollection_List<TopoDS_Shape> arguments,tools;
        arguments.Append(input);
        for(const auto& domain:custom.removal_domains)
            tools.Append(domain);
        TopoDS_Shape direct;
        if(volume(custom.shape)<volume(input)) {
            BRepAlgoAPI_Cut operation;
            operation.SetArguments(arguments);operation.SetTools(tools);
            operation.SetNonDestructive(true);operation.SetRunParallel(false);
            operation.Build();
            require(operation.IsDone()&&!operation.Shape().IsNull(),
                "Direct two-route Fillet CUT failed");
            direct=operation.Shape();
        } else {
            BRepAlgoAPI_Fuse operation;
            operation.SetArguments(arguments);operation.SetTools(tools);
            operation.SetNonDestructive(true);operation.SetRunParallel(false);
            operation.Build();
            require(operation.IsDone()&&!operation.Shape().IsNull(),
                "Direct two-route Fillet FUSE failed");
            direct=operation.Shape();
        }
        require(BRepCheck_Analyzer(direct,true,true,false).IsValid(),
            "Direct two-route Fillet reference is invalid");
        if(compare_reference) {
            const auto reference=reference_fillet(input,edges,radius);
            near(volume(custom.shape),volume(reference),
                "Two-route cylinder-intersection node volume differs from OCCT");
            near(area(custom.shape),area(reference),
                "Two-route cylinder-intersection node area differs from OCCT");
        } else {
            near(volume(custom.shape),volume(direct),
                "Separated two-route Fillet added a node connector");
            near(area(custom.shape),area(direct),
                "Separated two-route Fillet changed an analytical route end");
            BRepAlgoAPI_Common overlap(custom.removal_domains[0],
                custom.removal_domains[1]);
            overlap.Build();
            require(overlap.IsDone(),
                "Two-route Fillet domains could not be intersected");
            if(volume(overlap.Shape())<=1.0e-9)
            for(const auto& faces:custom.fillet_faces) {
                bool exact_end{};
                for(const auto& face:faces) {
                    if(BRepAdaptor_Surface(face,true).GetType()!=
                            GeomAbs_Cylinder)continue;
                    std::size_t circles{};
                    for(TopExp_Explorer boundary(face,TopAbs_EDGE);
                            boundary.More();boundary.Next())
                        circles+=BRepAdaptor_Curve(TopoDS::Edge(
                            boundary.Current())).GetType()==GeomAbs_Circle;
                    exact_end|=circles>=2;
                }
                require(exact_end,
                    "Separated two-route Fillet lost a circular end section");
            }
        }
    } else {
        const auto reference=reference_fillet(input,edges,radius);
        near(volume(custom.shape),volume(reference),
            "ZIMA Fillet node volume differs from OCCT");
        near(area(custom.shape),area(reference),
            "ZIMA Fillet node area differs from OCCT");
    }
}

TopoDS_Shape reference_fillet(const TopoDS_Shape& input,
        const std::vector<TopoDS_Edge>& edges,double radius) {
    BRepFilletAPI_MakeFillet fillet(input);
    for(const auto& edge:edges)fillet.Add(radius,edge);
    fillet.Build();
    require(fillet.IsDone()&&!fillet.Shape().IsNull(),
        "OCCT reference Fillet failed");
    require(BRepCheck_Analyzer(fillet.Shape()).IsValid(),
        "OCCT reference Fillet is invalid");
    return fillet.Shape();
}

void verify_result(const TopoDS_Shape& input,
        const std::vector<TopoDS_Edge>& edges,double radius,
        double tolerance=1.0e-7) {
    const auto custom=zima::kernel::occt_planar_edge_fillet(
        input,edges,radius,tolerance);
    const auto reference=reference_fillet(input,edges,radius);
    require(!custom.shape.IsNull()&&custom.history&&
            custom.removal_domains.size()==edges.size()&&
            custom.analytic_removal_domains.size()==edges.size()&&
            std::ranges::all_of(custom.removal_domains,
                [](const auto& shape) {
                    return !shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid();
                })&&
            custom.fillet_faces.size()==edges.size()&&
            std::ranges::all_of(custom.fillet_faces,
                [](const auto& faces){return !faces.empty();}),
        "Custom planar Fillet omitted shape, removal domain, history or parent faces");
    const auto distance=[](const auto& first,const auto& second) {
        return std::hypot(first.x-second.x,first.y-second.y,
            first.z-second.z);
    };
    const auto dot=[](const auto& first,const auto& second) {
        return first.x*second.x+first.y*second.y+first.z*second.z;
    };
    for(const auto& domain:custom.analytic_removal_domains) {
        const zima::kernel::Vec3 source_axis{
            domain.source_end.x-domain.source_start.x,
            domain.source_end.y-domain.source_start.y,
            domain.source_end.z-domain.source_start.z};
        require(std::abs(std::hypot(domain.axis_direction.x,
                    domain.axis_direction.y,domain.axis_direction.z)-1.)<
                    1.0e-10&&
                dot(source_axis,domain.axis_direction)>0.&&
                std::abs(distance(domain.center_at_start,
                    domain.first_tangent_at_start)-domain.radius)<1.0e-7&&
                std::abs(distance(domain.center_at_start,
                    domain.second_tangent_at_start)-domain.radius)<1.0e-7&&
                domain.axial_extension==0.,
            "Custom Fillet analytic removal domain is incomplete");
    }
    require(custom.metrics.requested_edges==edges.size()&&
            custom.metrics.cutter_solids==edges.size()&&
            custom.metrics.generated_fillet_faces>=edges.size(),
        "Custom planar Fillet metrics are incomplete");
    for(const auto& domain:custom.removal_domains) {
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> faces;
        TopExp::MapShapes(domain,TopAbs_FACE,faces);
        require(faces.Extent()==5,
            "Custom Fillet profile contains auxiliary closure faces");
    }
    for(const auto& faces:custom.fillet_faces)
        for(const auto& face:faces) {
            const BRepAdaptor_Surface support(face,true);
            require(support.GetType()==GeomAbs_Cylinder&&
                    std::abs(support.Cylinder().Radius()-radius)<1.0e-7,
                "Custom Fillet face is not the requested exact cylinder");
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> boundary_edges;
            TopExp::MapShapes(face,TopAbs_EDGE,boundary_edges);
            require(boundary_edges.Extent()==4,
                "Custom Fillet face is not bounded by four exact edges");
            std::size_t line_count{},circle_count{};
            for(int index=1;index<=boundary_edges.Extent();++index) {
                switch(BRepAdaptor_Curve(TopoDS::Edge(
                        boundary_edges.FindKey(index))).GetType()) {
                case GeomAbs_Line:++line_count;break;
                case GeomAbs_Circle:++circle_count;break;
                default:break;
                }
            }
            require(line_count==2&&circle_count==2,
                "Custom Fillet face boundary lost its two lines and two circular arcs");
        }
    for(std::size_t index=0;index<edges.size();++index) {
        bool generated_face_found=false;
        for(const auto& descendant:custom.Generated(edges[index]))
            if(descendant.ShapeType()==TopAbs_FACE&&
               BRepAdaptor_Surface(TopoDS::Face(descendant),true).GetType()==
                   GeomAbs_Cylinder)
                generated_face_found=true;
        require(generated_face_found,
            "Custom Fillet adapter omitted edge-to-face ancestry");
    }
    near(volume(custom.shape),volume(reference),
        "Custom planar Fillet volume differs from OCCT");
    near(area(custom.shape),area(reference),
        "Custom planar Fillet area differs from OCCT");
    for(const auto type:{TopAbs_FACE,TopAbs_EDGE,TopAbs_VERTEX}) {
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> custom_topology,reference_topology;
        TopExp::MapShapes(custom.shape,type,custom_topology);
        TopExp::MapShapes(reference,type,reference_topology);
        if(custom_topology.Extent()!=reference_topology.Extent())
            throw std::runtime_error(
                "Custom planar Fillet retained auxiliary result topology type="+
                std::to_string(static_cast<int>(type))+" custom="+
                std::to_string(custom_topology.Extent())+" reference="+
                std::to_string(reference_topology.Extent()));
    }
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> custom_edges;
    TopExp::MapShapes(custom.shape,TopAbs_EDGE,custom_edges);
    for(TopExp_Explorer item(input,TopAbs_EDGE);item.More();item.Next()) {
        const auto source=TopoDS::Edge(item.Current());
        const bool touches_selection=std::ranges::any_of(edges,
            [&](const auto& selected) {
                return source.IsSame(selected)||
                    shares_endpoint(source,selected);
            });
        if(!touches_selection)
            require(custom_edges.Contains(source),
                "Custom Fillet rebuilt an unrelated input edge");
    }
    for(int index=1;index<=custom_edges.Extent();++index) {
        const BRepAdaptor_Curve curve(
            TopoDS::Edge(custom_edges.FindKey(index)));
        require(GCPnts_AbscissaPoint::Length(
                    curve,curve.FirstParameter(),curve.LastParameter())>
                    1.0e-7,
            "Custom Fillet produced a degenerate result edge");
    }
}

void verify_circular_result(const TopoDS_Shape& input,
        const TopoDS_Edge& edge,double radius,
        const zima::kernel::OcctPlanarEdgeEndFaces& ends={}) {
    const std::array edges{edge};
    const std::array end_faces{ends};
    const auto custom=zima::kernel::occt_planar_edge_fillet(input,edges,
        radius,1.0e-7,end_faces);
    const auto reference=reference_fillet(input,{edge},radius);
    require(custom.history&&
            BRepCheck_Analyzer(custom.shape,true,true,false).IsValid()&&
            custom.analytic_removal_domains.size()==1&&
            custom.analytic_removal_domains.front().path_kind==
                zima::kernel::EdgeFilletPathKind::Circular&&
            custom.analytic_removal_domains.front().path_radius>0.&&
            custom.analytic_removal_domains.front().sweep_angle_radians>0.&&
            custom.fillet_faces.size()==1&&
            !custom.fillet_faces.front().empty(),
        "Circular ZIMA Fillet omitted its exact revolved domain or ancestry");
    bool torus=false;
    for(const auto& face:custom.fillet_faces.front()) {
        const BRepAdaptor_Surface surface(face,true);
        if(surface.GetType()==GeomAbs_Torus&&
           std::abs(surface.Torus().MinorRadius()-radius)<1.0e-7)
            torus=true;
    }
    require(torus,"Circular ZIMA Fillet did not publish its exact torus face");
    bool generated=false;
    for(const auto& descendant:custom.Generated(edge))
        generated|=descendant.ShapeType()==TopAbs_FACE;
    require(generated,
        "Circular ZIMA Fillet omitted edge-to-torus ancestry");
    near(volume(custom.shape),volume(reference),
        "Circular ZIMA Fillet volume differs from OCCT");
    near(area(custom.shape),area(reference),
        "Circular ZIMA Fillet area differs from OCCT");
}

zima::kernel::OcctPlanarEdgeEndFaces circular_end_faces(
        const TopoDS_Shape& shape,const TopoDS_Edge& edge) {
    const BRepAdaptor_Curve curve(edge);
    require(curve.GetType()==GeomAbs_Circle,
        "Circular end-face fixture requires a circular path");
    gp_Pnt first_point,last_point;
    gp_Vec first_derivative,last_derivative;
    curve.D1(curve.FirstParameter(),first_point,first_derivative);
    curve.D1(curve.LastParameter(),last_point,last_derivative);
    zima::kernel::OcctPlanarEdgeEndFaces result;
    for(TopExp_Explorer item(shape,TopAbs_FACE);item.More();item.Next()) {
        const auto face=TopoDS::Face(item.Current());
        const BRepAdaptor_Surface support(face,true);
        if(support.GetType()!=GeomAbs_Plane)continue;
        const auto normal=support.Plane().Axis().Direction();
        const auto accepts=[&](const gp_Pnt& endpoint,
                const gp_Vec& derivative) {
            return support.Plane().Distance(endpoint)<=1.0e-7&&
                std::abs(normal.Dot(gp_Dir(derivative)))>.9&&
                BRepClass_FaceClassifier(face,endpoint,1.0e-7).State()==
                    TopAbs_ON;
        };
        if(accepts(first_point,first_derivative))result.first=face;
        if(accepts(last_point,last_derivative))result.last=face;
    }
    require(!result.first.IsNull()&&!result.last.IsNull()&&
            !result.first.IsSame(result.last),
        "Quarter-cylinder fixture lost its two radial end faces");
    return result;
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

struct StraightSplineFixture {
    TopoDS_Shape shape;
    TopoDS_Edge edge;
};

StraightSplineFixture straight_spline_fixture() {
    // This is an exact straight segment with deliberately non-uniform speed:
    // parameter 0.5 lies at x=6, while half of its arc length lies at x=10.
    // A midpoint profile based on the parameter interval therefore creates a
    // shifted tool and this fixture catches that regression.
    NCollection_Array1<gp_Pnt> poles(1,3);
    poles.SetValue(1,gp_Pnt(0,0,0));
    poles.SetValue(2,gp_Pnt(2,0,0));
    poles.SetValue(3,gp_Pnt(20,0,0));
    NCollection_Array1<double> knots(1,2);
    knots.SetValue(1,0.);knots.SetValue(2,1.);
    NCollection_Array1<int> multiplicities(1,2);
    multiplicities.SetValue(1,3);multiplicities.SetValue(2,3);
    const Handle(Geom_BSplineCurve) spline=new Geom_BSplineCurve(
        poles,knots,multiplicities,2,false);
    const auto spline_edge=BRepBuilderAPI_MakeEdge(spline).Edge();
    BRepBuilderAPI_MakeWire wire;
    wire.Add(spline_edge);
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Pnt(20,0,0),gp_Pnt(20,20,0)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Pnt(20,20,0),gp_Pnt(0,20,0)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Pnt(0,20,0),gp_Pnt(0,0,0)).Edge());
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,12),false,true);
    prism.Build();
    require(prism.IsDone()&&BRepCheck_Analyzer(prism.Shape()).IsValid(),
        "Straight B-spline prism fixture failed");
    TopoDS_Edge result_edge;
    for(TopExp_Explorer item(prism.Shape(),TopAbs_EDGE);
            item.More();item.Next()) {
        const auto candidate=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(candidate);
        if(curve.GetType()!=GeomAbs_BSplineCurve)continue;
        const auto first=curve.Value(curve.FirstParameter());
        const auto last=curve.Value(curve.LastParameter());
        if(std::abs(first.Z())<1.0e-9&&std::abs(last.Z())<1.0e-9) {
            result_edge=candidate;break;
        }
    }
    require(!result_edge.IsNull(),
        "Straight B-spline prism lost its authored path edge");
    return {prism.Shape(),result_edge};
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
        zima::kernel::OcctPlanarEdgeEndFaces candidate_ends;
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
            (first?candidate_ends.first:candidate_ends.last)=candidate;
        }
        if(!candidate_ends.first.IsNull()||!candidate_ends.last.IsNull()) {
            fixture.edge=edge;fixture.ends=candidate_ends;return fixture;
        }
    }
    throw std::runtime_error(
        "Wedge fixture did not expose a straight edge with an angled end face");
}

struct TangentEndFixture {
    TopoDS_Shape shape;
    std::array<TopoDS_Edge,2> route;
    TopoDS_Face end_face;
};

struct HalfTurnRouteFixture {
    TopoDS_Shape shape;
    std::array<TopoDS_Edge,3> route;
};

struct SplineRouteFixture {
    TopoDS_Shape shape;
    std::array<TopoDS_Edge,3> route;
};

struct ReturningTerminalRouteFixture {
    TopoDS_Shape shape;
    std::array<TopoDS_Edge,5> route;
};

ReturningTerminalRouteFixture returning_terminal_route_fixture() {
    constexpr double small_radius=10.,turn_radius=30.;
    const gp_Pnt p0(0,0,0),p1(100,0,0);
    const gp_Pnt small_center(100,10,0);
    const gp_Pnt p2(small_center.X()+small_radius*.5,
        small_center.Y()-small_radius*std::sqrt(3.)/2.,0);
    const gp_Pnt p3(p2.X()+100.*std::sqrt(3.)/2.,p2.Y()+50.,0);
    const gp_Pnt turn_center(p3.X()-turn_radius*.5,
        p3.Y()+turn_radius*std::sqrt(3.)/2.,0);
    const gp_Pnt p4(turn_center.X()-turn_radius*.5,
        turn_center.Y()+turn_radius*std::sqrt(3.)/2.,0);
    const gp_Pnt p5(p4.X()-70.*std::sqrt(3.)/2.,p4.Y()-35.,0);
    const gp_Pnt p6(0,p5.Y(),0);
    const std::array profile{
        BRepBuilderAPI_MakeEdge(p0,p1).Edge(),
        BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(small_center,
            gp_Dir(0,0,1)),small_radius),-std::numbers::pi/2.,
            -std::numbers::pi/3.).Edge(),
        BRepBuilderAPI_MakeEdge(p2,p3).Edge(),
        BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(turn_center,
            gp_Dir(0,0,1)),turn_radius),-std::numbers::pi/3.,
            2.*std::numbers::pi/3.).Edge(),
        BRepBuilderAPI_MakeEdge(p4,p5).Edge(),
        BRepBuilderAPI_MakeEdge(p5,p6).Edge(),
        BRepBuilderAPI_MakeEdge(p6,p0).Edge()};
    BRepBuilderAPI_MakeWire wire;
    for(const auto& edge:profile)wire.Add(edge);
    require(wire.IsDone(),
        "Returning-terminal Fillet fixture could not construct its profile");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,20),false,true);
    prism.Build();
    require(prism.IsDone()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        "Returning-terminal Fillet fixture could not construct its solid");
    ReturningTerminalRouteFixture result{prism.Shape()};
    const std::array starts{p0,p1,p2,p3,p4};
    const std::array ends{p1,p2,p3,p4,p5};
    for(TopExp_Explorer item(result.shape,TopAbs_EDGE);
            item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        const auto first=curve.Value(curve.FirstParameter());
        const auto last=curve.Value(curve.LastParameter());
        if(std::abs(first.Z()-20.)>1.0e-9||
           std::abs(last.Z()-20.)>1.0e-9)continue;
        for(std::size_t index=0;index<result.route.size();++index) {
            const bool expected=(index==1||index==3)
                ?curve.GetType()==GeomAbs_Circle
                :curve.GetType()==GeomAbs_Line;
            const gp_Pnt expected_first(starts[index].X(),
                starts[index].Y(),20.);
            const gp_Pnt expected_last(ends[index].X(),ends[index].Y(),20.);
            if(expected&&((first.Distance(expected_first)<=1.0e-9&&
                          last.Distance(expected_last)<=1.0e-9)||
                         (first.Distance(expected_last)<=1.0e-9&&
                          last.Distance(expected_first)<=1.0e-9)))
                result.route[index]=edge;
        }
    }
    require(std::ranges::none_of(result.route,
                [](const auto& edge){return edge.IsNull();}),
        "Returning-terminal Fillet fixture lost a top route edge");
    return result;
}

HalfTurnRouteFixture half_turn_route_fixture() {
    const gp_Pnt first(0,0,0),lower(100,0,0),upper(100,100,0),
        last(0,100,0);
    const auto lower_line=BRepBuilderAPI_MakeEdge(first,lower).Edge();
    const auto half_circle=BRepBuilderAPI_MakeEdge(
        gp_Circ(gp_Ax2(gp_Pnt(100,50,0),gp_Dir(0,0,1)),50.),
        -std::numbers::pi/2.,std::numbers::pi/2.).Edge();
    const auto upper_line=BRepBuilderAPI_MakeEdge(upper,last).Edge();
    const auto closure=BRepBuilderAPI_MakeEdge(last,first).Edge();
    BRepBuilderAPI_MakeWire wire;
    for(const auto& edge:{lower_line,half_circle,upper_line,closure})
        wire.Add(edge);
    require(wire.IsDone(),
        "Half-turn Fillet fixture could not construct its profile");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,20),false,true);
    prism.Build();
    require(prism.IsDone()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        "Half-turn Fillet fixture could not construct its solid");
    HalfTurnRouteFixture result{prism.Shape()};
    const std::array starts{gp_Pnt(0,0,20),gp_Pnt(100,0,20),
        gp_Pnt(100,100,20)};
    const std::array ends{gp_Pnt(100,0,20),gp_Pnt(100,100,20),
        gp_Pnt(0,100,20)};
    for(TopExp_Explorer item(result.shape,TopAbs_EDGE);
            item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        const auto a=curve.Value(curve.FirstParameter());
        const auto b=curve.Value(curve.LastParameter());
        for(std::size_t index=0;index<result.route.size();++index) {
            const bool expected=index==1
                ?curve.GetType()==GeomAbs_Circle
                :curve.GetType()==GeomAbs_Line;
            if(expected&&((a.Distance(starts[index])<=1.0e-9&&
                          b.Distance(ends[index])<=1.0e-9)||
                         (a.Distance(ends[index])<=1.0e-9&&
                          b.Distance(starts[index])<=1.0e-9)))
                result.route[index]=edge;
        }
    }
    require(std::ranges::none_of(result.route,
                [](const auto& edge){return edge.IsNull();}),
        "Half-turn Fillet fixture lost a top route edge");
    return result;
}

SplineRouteFixture spline_route_fixture() {
    constexpr double height=20.;
    const gp_Pnt p0(0,0,0),p1(40,0,0),p2(80,30,0),
        p3(120,30,0),p4(120,80,0),p5(0,80,0);
    NCollection_Array1<gp_Pnt> poles(1,4);
    poles.SetValue(1,p1);
    poles.SetValue(2,gp_Pnt(55,0,0));
    poles.SetValue(3,gp_Pnt(65,30,0));
    poles.SetValue(4,p2);
    NCollection_Array1<double> knots(1,2);
    knots.SetValue(1,0.);knots.SetValue(2,1.);
    NCollection_Array1<int> multiplicities(1,2);
    multiplicities.SetValue(1,4);multiplicities.SetValue(2,4);
    const Handle(Geom_BSplineCurve) spline=new Geom_BSplineCurve(
        poles,knots,multiplicities,3,false);
    const std::array profile{
        BRepBuilderAPI_MakeEdge(p0,p1).Edge(),
        BRepBuilderAPI_MakeEdge(spline).Edge(),
        BRepBuilderAPI_MakeEdge(p2,p3).Edge(),
        BRepBuilderAPI_MakeEdge(p3,p4).Edge(),
        BRepBuilderAPI_MakeEdge(p4,p5).Edge(),
        BRepBuilderAPI_MakeEdge(p5,p0).Edge()};
    BRepBuilderAPI_MakeWire wire;
    for(const auto& edge:profile)wire.Add(edge);
    require(wire.IsDone(),
        "B-spline route Fillet fixture could not construct its profile");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,height),false,true);
    prism.Build();
    require(prism.IsDone()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        "B-spline route Fillet fixture could not construct its solid");

    SplineRouteFixture result{prism.Shape()};
    const std::array starts{gp_Pnt(p0.X(),p0.Y(),height),
        gp_Pnt(p1.X(),p1.Y(),height),gp_Pnt(p2.X(),p2.Y(),height)};
    const std::array ends{gp_Pnt(p1.X(),p1.Y(),height),
        gp_Pnt(p2.X(),p2.Y(),height),gp_Pnt(p3.X(),p3.Y(),height)};
    for(TopExp_Explorer item(result.shape,TopAbs_EDGE);
            item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        const auto first=curve.Value(curve.FirstParameter());
        const auto last=curve.Value(curve.LastParameter());
        for(std::size_t index=0;index<result.route.size();++index) {
            const bool expected=index==1
                ?curve.GetType()==GeomAbs_BSplineCurve
                :curve.GetType()==GeomAbs_Line;
            if(expected&&((first.Distance(starts[index])<=1.0e-9&&
                          last.Distance(ends[index])<=1.0e-9)||
                         (first.Distance(ends[index])<=1.0e-9&&
                          last.Distance(starts[index])<=1.0e-9)))
                result.route[index]=edge;
        }
    }
    require(std::ranges::none_of(result.route,
                [](const auto& edge){return edge.IsNull();}),
        "B-spline route Fillet fixture lost a top route edge");
    return result;
}

TangentEndFixture tangent_end_fixture() {
    const gp_Pnt p0(0,0,0),p1(20,0,0),p2(25,5,0),
        p3(25,20,0),p4(0,20,0);
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(p0,p1).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Circ(gp_Ax2(gp_Pnt(20,5,0),gp_Dir(0,0,1)),5.),
        -std::numbers::pi/2.,0.).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(p2,p3).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(p3,p4).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(p4,p0).Edge());
    require(wire.IsDone(),
        "Tangent end fixture could not construct its profile");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,10),false,true);
    prism.Build();
    require(prism.IsDone()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        "Tangent end fixture could not construct its solid");

    TangentEndFixture result;
    result.shape=prism.Shape();
    for(TopExp_Explorer item(result.shape,TopAbs_EDGE);
            item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        gp_Pnt first,last;
        curve.D0(curve.FirstParameter(),first);
        curve.D0(curve.LastParameter(),last);
        if(std::abs(first.Z())>1.0e-9||std::abs(last.Z())>1.0e-9)
            continue;
        if(curve.GetType()==GeomAbs_Line&&
           ((first.Distance(p0)<1.0e-9&&last.Distance(p1)<1.0e-9)||
            (first.Distance(p1)<1.0e-9&&last.Distance(p0)<1.0e-9)))
            result.route[0]=edge;
        if(curve.GetType()==GeomAbs_Circle&&
           ((first.Distance(p1)<1.0e-9&&last.Distance(p2)<1.0e-9)||
            (first.Distance(p2)<1.0e-9&&last.Distance(p1)<1.0e-9)))
            result.route[1]=edge;
    }
    for(TopExp_Explorer item(result.shape,TopAbs_FACE);
            item.More();item.Next()) {
        const auto candidate=TopoDS::Face(item.Current());
        const BRepAdaptor_Surface support(candidate,true);
        if(support.GetType()!=GeomAbs_Plane||
           support.Plane().Distance(p2)>1.0e-9||
           std::abs(std::abs(support.Plane().Axis().Direction().X())-1.)>
                1.0e-9)
            continue;
        const auto state=BRepClass_FaceClassifier(
            candidate,p2,1.0e-7).State();
        if(state==TopAbs_IN||state==TopAbs_ON) {
            result.end_face=candidate;
            break;
        }
    }
    require(!result.route[0].IsNull()&&!result.route[1].IsNull()&&
            !result.end_face.IsNull(),
        "Tangent end fixture lost its route or terminal face");
    return result;
}

TopoDS_Shape common_solid(const TopoDS_Shape& first,
        const TopoDS_Shape& second,const char* message) {
    BRepAlgoAPI_Common common(first,second);
    common.SetNonDestructive(true);
    common.Build();
    require(common.IsDone()&&!common.Shape().IsNull()&&
            BRepCheck_Analyzer(common.Shape(),true,true,false).IsValid(),
        message);
    return common.Shape();
}

TopoDS_Shape ellipse_prism(double major_radius,double minor_radius,
        double height) {
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(gp_Elips(gp_Ax2(
        gp_Pnt(0,0,0),gp_Dir(0,0,1),gp_Dir(1,0,0)),major_radius,
        minor_radius)).Edge());
    require(wire.IsDone(),"Ellipse rolling-support wire failed");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,height),false,true);
    prism.Build();
    require(prism.IsDone()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        "Ellipse rolling-support prism failed");
    return prism.Shape();
}

TopoDS_Shape spline_prism(double height) {
    NCollection_Array1<gp_Pnt> poles(1,3);
    poles.SetValue(1,gp_Pnt(-100,0,0));
    poles.SetValue(2,gp_Pnt(0,-80,0));
    poles.SetValue(3,gp_Pnt(100,0,0));
    NCollection_Array1<double> knots(1,2);
    knots.SetValue(1,0.);knots.SetValue(2,1.);
    NCollection_Array1<int> multiplicities(1,2);
    multiplicities.SetValue(1,3);multiplicities.SetValue(2,3);
    const Handle(Geom_BSplineCurve) spline=new Geom_BSplineCurve(
        poles,knots,multiplicities,2,false);
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(spline).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Pnt(100,0,0),gp_Pnt(100,120,0)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Pnt(100,120,0),gp_Pnt(-100,120,0)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(
        gp_Pnt(-100,120,0),gp_Pnt(-100,0,0)).Edge());
    require(wire.IsDone(),"Spline rolling-support wire failed");
    BRepBuilderAPI_MakeFace face(wire.Wire());
    BRepPrimAPI_MakePrism prism(face.Face(),gp_Vec(0,0,height),false,true);
    prism.Build();
    require(prism.IsDone()&&
            BRepCheck_Analyzer(prism.Shape(),true,true,false).IsValid(),
        "Spline rolling-support prism failed");
    return prism.Shape();
}

TopoDS_Edge rolling_support_edge(const TopoDS_Shape& shape,double height,
        GeomAbs_SurfaceType first_type,GeomAbs_SurfaceType second_type) {
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> edge_faces;
    TopExp::MapShapesAndAncestors(shape,TopAbs_EDGE,TopAbs_FACE,edge_faces);
    for(int index=1;index<=edge_faces.Extent();++index) {
        const auto edge=TopoDS::Edge(edge_faces.FindKey(index));
        const BRepAdaptor_Curve curve(edge);
        const auto first=curve.Value(curve.FirstParameter());
        const auto last=curve.Value(curve.LastParameter());
        if(std::abs(first.X()-last.X())>1.0e-8||
           std::abs(first.Y()-last.Y())>1.0e-8||
           std::abs(std::abs(first.Z()-last.Z())-height)>1.0e-8)
            continue;
        const auto& adjacent=edge_faces.FindFromIndex(index);
        if(adjacent.Size()!=2)continue;
        std::array<TopoDS_Face,2> faces;
        std::array<GeomAbs_SurfaceType,2> types;
        std::size_t face_index{};
        for(const auto& value:adjacent) {
            faces[face_index]=TopoDS::Face(value);
            types[face_index]=BRepAdaptor_Surface(faces[face_index],true).
                GetType();
            ++face_index;
        }
        if(faces[0].IsSame(faces[1]))continue;
        if(types[0]==GeomAbs_Cylinder&&types[1]==GeomAbs_Cylinder&&
           BRepAdaptor_Surface(faces[0],true).Cylinder().Axis().Location().
                Distance(BRepAdaptor_Surface(faces[1],true).Cylinder().
                    Axis().Location())<1.0e-8)
            continue;
        if((types[0]==first_type&&types[1]==second_type)||
           (types[0]==second_type&&types[1]==first_type))return edge;
    }
    return {};
}

gp_Dir face_normal_on_edge(const TopoDS_Face& face,
        const TopoDS_Edge& edge) {
    double first{},last{};
    const auto pcurve=BRep_Tool::CurveOnSurface(edge,face,first,last);
    require(!pcurve.IsNull(),
        "Rolling-support contact lost its face parameter curve");
    const auto uv=pcurve->Value((first+last)/2.);
    gp_Pnt point;gp_Vec du,dv;
    BRepAdaptor_Surface surface(face,true);
    surface.D1(uv.X(),uv.Y(),point,du,dv);
    auto normal=du.Crossed(dv);
    require(normal.SquareMagnitude()>1.0e-18,
        "Rolling-support contact has a degenerate normal");
    if(face.Orientation()==TopAbs_REVERSED)normal.Reverse();
    return gp_Dir(normal);
}

std::vector<GeomAbs_SurfaceType> rolling_support_contacts(
        const TopoDS_Shape& shape,double fillet_radius,double height) {
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> edge_faces;
    TopExp::MapShapesAndAncestors(shape,TopAbs_EDGE,TopAbs_FACE,edge_faces);
    std::vector<GeomAbs_SurfaceType> result;
    for(int index=1;index<=edge_faces.Extent();++index) {
        const auto edge=TopoDS::Edge(edge_faces.FindKey(index));
        const BRepAdaptor_Curve curve(edge);
        const auto first=curve.Value(curve.FirstParameter());
        const auto last=curve.Value(curve.LastParameter());
        if(std::abs(std::abs(first.Z()-last.Z())-height)>1.0e-7)
            continue;
        const auto& adjacent=edge_faces.FindFromIndex(index);
        if(adjacent.Size()!=2)continue;
        std::array<TopoDS_Face,2> faces;
        std::size_t face_index{};
        for(const auto& value:adjacent)faces[face_index++]=TopoDS::Face(value);
        std::optional<std::size_t> fillet_index;
        for(std::size_t current=0;current<2;++current) {
            const BRepAdaptor_Surface surface(faces[current],true);
            if(surface.GetType()==GeomAbs_Cylinder&&
               std::abs(surface.Cylinder().Radius()-fillet_radius)<1.0e-7)
                fillet_index=current;
        }
        if(!fillet_index)continue;
        const std::size_t support_index=1-*fillet_index;
        const double dot=std::abs(face_normal_on_edge(faces[*fillet_index],
            edge).Dot(face_normal_on_edge(faces[support_index],edge)));
        require(dot>1.-1.0e-9,
            "Rolling-support Fillet is not geometrically tangent");
        result.push_back(BRepAdaptor_Surface(faces[support_index],true).
            GetType());
    }
    return result;
}

void verify_rolling_support(const TopoDS_Shape& input,
        const TopoDS_Edge& edge,double radius,double height,
        std::array<GeomAbs_SurfaceType,2> expected_contacts,
        const char* message) {
    require(!edge.IsNull(),message);
    const auto result=zima::kernel::occt_planar_edge_fillet(
        input,std::array{edge},radius,1.0e-7);
    require(result.history&&result.removal_domains.size()==1&&
            result.analytic_removal_domains.size()==1&&
            result.fillet_faces.size()==1&&
            !result.fillet_faces.front().empty()&&
            BRepCheck_Analyzer(result.shape,true,true,false).IsValid(),
        message);
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> tool_faces;
    TopExp::MapShapes(result.removal_domains.front(),TopAbs_FACE,tool_faces);
    require(tool_faces.Extent()==5,
        "Rolling-support Fillet did not use its three-edge exact profile");
    auto contacts=rolling_support_contacts(result.shape,radius,height);
    require(contacts.size()==2,
        "Rolling-support Fillet lost one of its two tangent contacts");
    std::ranges::sort(contacts);
    std::ranges::sort(expected_contacts);
    require(std::ranges::equal(contacts,expected_contacts),message);
    const std::array reversed_edges{TopoDS::Edge(edge.Reversed())};
    const auto reversed=zima::kernel::occt_planar_edge_fillet(input,
        reversed_edges,radius,1.0e-7,{},
        zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
    require(reversed.history&&
            BRepCheck_Analyzer(reversed.shape,true,true,false).IsValid(),
        "Reversed rolling-support Fillet is invalid");
    near(volume(reversed.shape),volume(result.shape),
        "Rolling-support Fillet volume depends on route orientation");
    near(area(reversed.shape),area(result.shape),
        "Rolling-support Fillet area depends on route orientation");
    auto reversed_contacts=rolling_support_contacts(reversed.shape,radius,
        height);
    std::ranges::sort(reversed_contacts);
    require(std::ranges::equal(reversed_contacts,expected_contacts),
        "Reversed rolling-support Fillet lost an exact tangent contact");
}

void verify_cylindrical_rib_route() {
    const auto box=BRepPrimAPI_MakeBox(gp_Pnt(-70,-12,-10),140,24,20).Shape();
    std::vector<TopoDS_Edge> long_edges;
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> box_edges;TopExp::MapShapes(box,TopAbs_EDGE,box_edges);
    for(const auto& e:box_edges) {
        const auto edge=TopoDS::Edge(e);BRepAdaptor_Curve curve(edge);
        if(std::abs(curve.Value(curve.FirstParameter()).X()-curve.Value(curve.LastParameter()).X())>100.)long_edges.push_back(edge);
    }
    const auto rib=zima::kernel::occt_planar_edge_fillet(box,long_edges,4.,1.e-7).Shape();
    TopoDS_Shape input=rib;
    for(double x:{-70.,70.})input=BRepAlgoAPI_Fuse(input,BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x,0,-30),gp_Dir(0,0,1)),40,60).Shape()).Shape();
    require(BRepCheck_Analyzer(input).IsValid(),"Cylindrical rib fixture is invalid");
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> adjacent;
    TopExp::MapShapesAndAncestors(input,TopAbs_EDGE,TopAbs_FACE,adjacent);
    std::array<std::vector<TopoDS_Edge>,2> routes;
    for(int i=1;i<=adjacent.Extent();++i) {
        const auto& faces=adjacent.FindFromIndex(i);if(faces.Size()!=2)continue;
        std::optional<unsigned> boss;bool rib_support=false;
        for(const auto& face:faces) {
            BRepAdaptor_Surface surface(TopoDS::Face(face));
            if(surface.GetType()==GeomAbs_Cylinder) {
                if(std::abs(surface.Cylinder().Radius()-40.)<1.e-7)boss=surface.Cylinder().Location().X()<0?0u:1u;
                else if(std::abs(surface.Cylinder().Radius()-4.)<1.e-7)rib_support=true;
            } else if(surface.GetType()==GeomAbs_Plane) {
                const auto p=surface.Plane().Location();
                if(std::abs(std::abs(p.Z())-10.)<1.e-7||std::abs(std::abs(p.Y())-12.)<1.e-7)rib_support=true;
            }
        }
        if(boss&&rib_support)routes[*boss].push_back(TopoDS::Edge(adjacent.FindKey(i)));
    }
    require(routes[0].size()>=8&&routes[1].size()>=8,"Cylindrical rib lost its closed corner routes");
    std::optional<double> expected_volume;
    for(double tolerance:{1.e-7,1.e-6})for(bool reverse:{false,true}) {
        std::vector<TopoDS_Edge> selected;
        for(auto route:routes) {
            if(reverse){std::ranges::reverse(route);for(auto& edge:route)edge.Reverse();}
            selected.insert(selected.end(),route.begin(),route.end());
        }
        const std::array counts{routes[0].size(),routes[1].size()};
        const auto result=zima::kernel::occt_planar_edge_fillet(input,selected,3.,tolerance,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,counts);
        require(BRepCheck_Analyzer(result.shape,true,true,false).IsValid(),"Cylindrical rib blend is invalid");
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> solids,treatments;TopExp::MapShapes(result.shape,TopAbs_SOLID,solids);
        require(solids.Extent()==1,"Cylindrical rib blend is not one solid");
        for(const auto& faces:result.fillet_faces){require(!faces.empty(),"Cylindrical rib lost member ancestry");for(const auto& f:faces)treatments.Add(f);}
        NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> boundaries;TopExp::MapShapesAndAncestors(result.shape,TopAbs_EDGE,TopAbs_FACE,boundaries);
        unsigned contacts{};
        for(int i=1;i<=boundaries.Extent();++i) {
            const auto& faces=boundaries.FindFromIndex(i);require(faces.Size()==2,"Cylindrical rib has an open or non-manifold boundary");
            auto it=faces.cbegin();const auto a=TopoDS::Face(*it++),b=TopoDS::Face(*it);
            if(treatments.Contains(a)==treatments.Contains(b))continue;
            const double dot=std::abs(face_normal_on_edge(a,TopoDS::Edge(boundaries.FindKey(i))).Dot(
                face_normal_on_edge(b,TopoDS::Edge(boundaries.FindKey(i)))));
            require(dot>1.-1.e-6,"Cylindrical rib lost tangent support contact");++contacts;
        }
        require(contacts>=16,"Cylindrical rib did not retain its support contacts");
        const double actual=volume(result.shape);require(actual>volume(input),"Concave cylindrical rib did not add material");
        if(expected_volume)require(std::abs(actual-*expected_volume)<1.e-3,"Cylindrical rib depends on selection order");else expected_volume=actual;
        // Away from the authored edge neighborhood, material membership must
        // stay identical. A merely valid solid can still contain extended flaps.
        for(double x=-45.;x<=45.;x+=5.)for(double y:{-19.,-15.,-9.,0.,9.,15.,19.})for(double z:{-19.,-15.,-9.,0.,9.,15.,19.}) {
            const gp_Pnt p(x,y,z);const auto vertex=BRepBuilderAPI_MakeVertex(p).Vertex();
            double distance=1.e100;
            for(const auto& edge:selected){BRepExtrema_DistShapeShape d(vertex,edge);if(d.IsDone())distance=std::min(distance,d.Value());}
            if(distance<=7.5)continue;
            const auto before=BRepClass3d_SolidClassifier(input,p,1.e-7).State();
            const auto after=BRepClass3d_SolidClassifier(result.shape,p,1.e-7).State();
            if(before!=TopAbs_ON&&after!=TopAbs_ON)require(before==after,"Cylindrical rib blend changed remote material");
        }
    }
}

void verify_oblique_round_route() {
    const auto box=BRepPrimAPI_MakeBox(60,40,50).Shape();
    const auto vertical=straight_edge_between(box,{0,0,0},{0,0,50});
    require(!vertical.IsNull(),"Oblique route fixture lost its vertical edge");
    const auto rounded=zima::kernel::occt_planar_edge_fillet(box,std::array{vertical},5.,1.e-7).Shape();
    const gp_Pln top(gp_Pnt(0,0,20),gp_Dir(-.3,-.2,1.));
    const auto plane=BRepBuilderAPI_MakeFace(top).Face();
    const auto half=BRepPrimAPI_MakeHalfSpace(plane,gp_Pnt(20,20,0)).Solid();
    BRepAlgoAPI_Common trim(rounded,half);trim.Build();
    require(trim.IsDone()&&BRepCheck_Analyzer(trim.Shape()).IsValid(),"Oblique route fixture trim failed");
    std::vector<TopoDS_Edge> route;
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> edges;TopExp::MapShapes(trim.Shape(),TopAbs_EDGE,edges);
    for(const auto& value:edges) {
        const auto edge=TopoDS::Edge(value);BRepAdaptor_Curve curve(edge);
        const auto a=curve.Value(curve.FirstParameter()),b=curve.Value(curve.LastParameter());
        if(top.Distance(a)>1.e-7||top.Distance(b)>1.e-7)continue;
        const auto p=curve.Value(.5*(curve.FirstParameter()+curve.LastParameter()));
        if(p.X()<6.||p.Y()<6.)route.push_back(edge);
    }
    require(route.size()==3,"Oblique route must contain two lines and one ellipse");
    const auto arc=std::ranges::find_if(route,[](const auto& edge){return BRepAdaptor_Curve(edge).GetType()==GeomAbs_Ellipse;});
    require(arc!=route.end(),"Oblique route did not exercise changing support angles");
    std::iter_swap(route.begin()+1,arc);
    for(const double radius:{1.,2.,5.}) {
        std::optional<double> expected_volume,expected_area;
        for(const bool reverse:{false,true}) {
            auto selected=route;
            if(reverse){std::ranges::reverse(selected);for(auto& edge:selected)edge.Reverse();}
            const std::array counts{selected.size()};
            const auto result=zima::kernel::occt_planar_edge_fillet(trim.Shape(),selected,radius,1.e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,counts);
            require(BRepCheck_Analyzer(result.shape,true,true,false).IsValid(),"Oblique rolling route is invalid");
            NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> treatments;
            for(const auto& faces:result.fillet_faces) {
                require(!faces.empty(),"Oblique rolling route lost a source member's ancestry");
                for(const auto& face:faces)treatments.Add(face);
            }
            std::size_t curvature_samples{};
            for(const auto& entry:treatments) {
                const auto face=TopoDS::Face(entry);
                if(BRepAdaptor_Surface(face).GetType()==GeomAbs_Plane)continue;
                double u0,u1,v0,v1;BRepTools::UVBounds(face,u0,u1,v0,v1);
                for(const double u:{.2,.5,.8})for(const double v:{.2,.5,.8}) {
                    const gp_Pnt2d uv(u0+u*(u1-u0),v0+v*(v1-v0));
                    if(BRepClass_FaceClassifier(face,uv,1.e-7).State()!=TopAbs_IN)continue;
                    GeomLProp_SLProps properties(BRep_Tool::Surface(face),uv.X(),uv.Y(),2,1.e-9);
                    require(properties.IsCurvatureDefined(),"Rolling envelope curvature is undefined");
                    const auto residual=std::min(std::abs(std::abs(properties.MaxCurvature())-1./radius),
                        std::abs(std::abs(properties.MinCurvature())-1./radius));
                    require(residual<1.e-4,"Rolling envelope lost its authored radius");++curvature_samples;
                }
            }
            require(curvature_samples>=9,"Rolling envelope radius was not sampled");
            NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> adjacent;
            TopExp::MapShapesAndAncestors(result.shape,TopAbs_EDGE,TopAbs_FACE,adjacent);
            std::size_t contacts{};
            for(int index=1;index<=adjacent.Extent();++index) {
                const auto& sides=adjacent.FindFromIndex(index);if(sides.Size()!=2)continue;
                auto it=sides.cbegin();const auto a=TopoDS::Face(*it++),b=TopoDS::Face(*it);
                if(treatments.Contains(a)==treatments.Contains(b))continue;
                const auto support=treatments.Contains(a)?b:a;BRepAdaptor_Surface surface(support);
                if(surface.GetType()==GeomAbs_Plane) {
                    const auto location=surface.Plane().Location();
                    const bool source_plane=top.Distance(location)<1.e-7||
                        std::abs(location.X())<1.e-7||std::abs(location.Y())<1.e-7;
                    if(!source_plane)continue;
                    const auto normal=surface.Plane().Axis().Direction();
                    if(std::abs(normal.Z())<1.e-7&&std::abs(surface.Plane().Distance(gp_Pnt(0,0,0)))>1.e-7)continue;
                } else if(surface.GetType()!=GeomAbs_Cylinder)continue;
                const auto edge=TopoDS::Edge(adjacent.FindKey(index));
                require(std::abs(face_normal_on_edge(a,edge).Dot(face_normal_on_edge(b,edge)))>1.-1.e-7,
                    "Oblique rolling route lost tangency to a support");++contacts;
            }
            require(contacts>=4,"Oblique rolling route lost its support contacts");
            GProp_GProps mass;BRepGProp::VolumeProperties(result.shape,mass,1.e-10);
            if(expected_volume){near(mass.Mass(),*expected_volume,"Oblique route volume depends on selection order");near(area(result.shape),*expected_area,"Oblique route area depends on selection order");}
            else {expected_volume=mass.Mass();expected_area=area(result.shape);}
        }
    }
}

void verify_closed_oblique_round_route() {
    const auto box=BRepPrimAPI_MakeBox(100,60,50).Shape();
    std::vector<TopoDS_Edge> longitudinal;
    for(double y:{0.,60.})for(double z:{0.,50.})
        longitudinal.push_back(straight_edge_between(box,{0,y,z},{100,y,z}));
    const auto rounded=zima::kernel::occt_planar_edge_fillet(box,longitudinal,6.,1.e-7).shape;
    for(double slope:{.5,1.}) {
        const gp_Pln plane(gp_Pnt(50,0,0),gp_Dir(1,0,slope));
        const auto half=BRepPrimAPI_MakeHalfSpace(BRepBuilderAPI_MakeFace(plane).Face(),gp_Pnt(90,30,25)).Solid();
        BRepAlgoAPI_Common trim(rounded,half);trim.Build();
        require(trim.IsDone()&&BRepCheck_Analyzer(trim.Shape()).IsValid(),"Closed oblique fixture trim failed");
        std::vector<TopoDS_Edge> route;
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> edges;
        TopExp::MapShapes(trim.Shape(),TopAbs_EDGE,edges);
        for(const auto& item:edges) {
            const auto edge=TopoDS::Edge(item);const BRepAdaptor_Curve curve(edge);
            if(plane.Distance(curve.Value(curve.FirstParameter()))<1.e-7&&
               plane.Distance(curve.Value(curve.LastParameter()))<1.e-7&&
               plane.Distance(curve.Value(.5*(curve.FirstParameter()+curve.LastParameter())))<1.e-7)
                route.push_back(edge);
        }
        require(route.size()==8,"Closed oblique route must have four lines and four ellipses");
        for(double radius:{.5,1.,2.}) {
            std::optional<double> expected_volume,expected_area;
            for(bool reverse:{false,true}) {
                auto selected=route;
                if(reverse){std::ranges::reverse(selected);for(auto& edge:selected)edge.Reverse();}
                const std::array counts{selected.size()};
                const auto result=zima::kernel::occt_planar_edge_fillet(trim.Shape(),selected,radius,1.e-7,{},
                    zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,counts);
                BRepCheck_Analyzer exact_check(result.shape,true,false,true);
                if(!exact_check.IsValid()) {
                    std::cerr<<"Closed oblique invalid slope="<<slope<<" radius="<<radius<<" input_exact="
                        <<BRepCheck_Analyzer(trim.Shape(),true,false,true).IsValid()<<'\n';
                    for(auto type:{TopAbs_FACE,TopAbs_EDGE,TopAbs_VERTEX})for(TopExp_Explorer it(result.shape,type);it.More();it.Next()) {
                        const auto checked=exact_check.Result(it.Current());
                        if(checked.IsNull())continue;
                        for(auto status:checked->Status())if(status!=BRepCheck_NoError)
                            std::cerr<<"  type="<<int(type)<<" status="<<int(status)<<'\n';
                        for(checked->InitContextIterator();checked->MoreShapeInContext();checked->NextShapeInContext())
                            for(auto status:checked->StatusOnShape())if(status!=BRepCheck_NoError) {
                                std::cerr<<"  type="<<int(type)<<" context="<<int(checked->ContextualShape().ShapeType())<<" status="<<int(status);
                                if(type==TopAbs_EDGE&&checked->ContextualShape().ShapeType()==TopAbs_FACE) {
                                    const auto edge=TopoDS::Edge(it.Current());
                                    const auto face=TopoDS::Face(checked->ContextualShape());
                                    BRepLib_CheckCurveOnSurface check(edge,face);check.Perform();
                                    std::cerr<<" surface="<<int(BRepAdaptor_Surface(face).GetType())<<" tolerance="<<BRep_Tool::Tolerance(edge)
                                        <<" residual="<<(check.IsDone()?check.MaxDistance():-1.);
                                }
                                std::cerr<<'\n';
                            }
                    }
                }
                require(exact_check.IsValid(),"Closed oblique blend is invalid");
                NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> treatments;
                for(const auto& faces:result.fillet_faces) {
                    require(!faces.empty(),"Closed oblique blend lost source ancestry");
                    for(const auto& face:faces)treatments.Add(face);
                }
                NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> adjacency;
                TopExp::MapShapesAndAncestors(result.shape,TopAbs_EDGE,TopAbs_FACE,adjacency);
                unsigned contacts{};
                for(int index=1;index<=adjacency.Extent();++index) {
                    const auto& faces=adjacency.FindFromIndex(index);
                    require(faces.Size()==2,"Closed oblique blend has a non-manifold edge");
                    auto it=faces.cbegin();const auto a=TopoDS::Face(*it++),b=TopoDS::Face(*it);
                    if(!treatments.Contains(a)&&!treatments.Contains(b))continue;
                    const auto edge=TopoDS::Edge(adjacency.FindKey(index));
                    if(BRep_Tool::Degenerated(edge))continue;
                    require(std::abs(face_normal_on_edge(a,edge).Dot(face_normal_on_edge(b,edge)))>1.-1.e-7,
                        "Closed oblique blend retained a sharp material flap at a support join");
                    ++contacts;
                }
                require(contacts>=16,"Closed oblique blend lost its contact boundaries");
                BRepAlgoAPI_Cut outside(result.shape,trim.Shape());
                require(outside.IsDone()&&volume(outside.Shape())<1.e-7,"Subtractive blend added material");
                const double actual_volume=volume(result.shape),actual_area=area(result.shape);
                if(expected_volume) {
                    near(actual_volume,*expected_volume,"Closed oblique volume depends on route direction");
                    near(actual_area,*expected_area,"Closed oblique area depends on route direction");
                } else {expected_volume=actual_volume;expected_area=actual_area;}
                std::cout<<"Closed oblique support joins slope="<<slope<<" radius="<<radius<<" reversed="<<reverse<<" contacts="<<contacts<<'\n';
            }
        }
    }
}

void verify_toroidal_runouts(double tangent_residual=0.) {
    using namespace zima::kernel;
    TopoDS_Shape plate=BRepPrimAPI_MakeBox(gp_Pnt(-50,-50,-10),100,100,20).Shape();
    for(const auto center:{gp_Pnt(90+tangent_residual,0,-20),gp_Pnt(0,90+tangent_residual,-20)})
        plate=BRepAlgoAPI_Cut(plate,BRepPrimAPI_MakeCylinder(gp_Ax2(center,gp_Dir(0,0,1)),60,40).Shape()).Shape();
    std::vector<TopoDS_Edge> rims;
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> plate_edges;
    TopExp::MapShapes(plate,TopAbs_EDGE,plate_edges);
    for(const auto& shape:plate_edges) {
        const auto edge=TopoDS::Edge(shape);BRepAdaptor_Curve c(edge);
        if(c.GetType()==GeomAbs_Circle&&std::abs(c.Circle().Radius()-60.)<1.e-7&&
                std::abs(c.Value(c.FirstParameter()).Z()-10.)<1.e-7)rims.push_back(edge);
    }
    require(rims.size()==2,"Toroidal fixture lost its two circular rims");
    const auto rounded=occt_planar_edge_fillet(plate,rims,5.,1.e-7).shape;
    BRepAlgoAPI_Fuse joined(rounded,BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0,0,-30),gp_Dir(0,0,1)),30,60).Shape());
    joined.SimplifyResult();const auto input=joined.Shape();
    require(BRepCheck_Analyzer(input).IsValid(),"Toroidal runout input is invalid");
    std::vector<TopoDS_Edge> route;
    NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> adjacent;
    TopExp::MapShapesAndAncestors(input,TopAbs_EDGE,TopAbs_FACE,adjacent);
    for(int i=1;i<=adjacent.Extent();++i) {
        const auto edge=TopoDS::Edge(adjacent.FindKey(i));BRepAdaptor_Curve c(edge);
        const auto point=c.Value(.5*(c.FirstParameter()+c.LastParameter()));
        if(point.Z()<4.9||point.Z()>10.1||point.X()<-1.e-6||point.Y()<-1.e-6)continue;
        bool boss=false,other=false;
        for(const auto& f:adjacent.FindFromIndex(i)) {
            BRepAdaptor_Surface surface(TopoDS::Face(f));
            boss=boss||(surface.GetType()==GeomAbs_Cylinder&&std::abs(surface.Cylinder().Radius()-30.)<1.e-7);
            other=other||surface.GetType()==GeomAbs_Plane||surface.GetType()==GeomAbs_Torus;
        }
        if(boss&&other)route.push_back(edge);
    }
    require(route.size()>=3,"Toroidal runout fixture lost its route");
    std::ostringstream original;BRepTools::Write(input,original);
    const std::vector<double> radii=tangent_residual==0.?
        std::vector<double>{1.,3.,5.,8.}:std::vector<double>{2.};
    std::optional<double> paired_volume;
    for(double radius:radii) {
        std::optional<double> expected;
        for(bool reverse:{false,true}) {
            auto selected=route;
            if(reverse){std::ranges::reverse(selected);for(auto& edge:selected)edge.Reverse();}
            const std::array counts{selected.size()};
            const auto result=occt_planar_edge_fillet(input,selected,radius,1.e-7,{},
                OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,counts);
            require(result.history&&BRepCheck_Analyzer(result.shape,true,false,true).IsValid(),
                "Toroidal runout did not produce an exact valid Body");
            BOPAlgo_ArgumentAnalyzer check;check.SetShape1(result.shape);check.SelfInterMode()=true;
            check.CurveOnSurfaceMode()=true;check.Perform();
            require(!check.HasFaulty(),"Toroidal runout has a self-intersection or inaccurate contact");
            NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> solids,treatments;
            TopExp::MapShapes(result.shape,TopAbs_SOLID,solids);
            require(solids.Extent()==1,"Toroidal runout lost its single solid");
            for(const auto& faces:result.fillet_faces){require(!faces.empty(),"Toroidal runout lost source ancestry");for(const auto& face:faces)treatments.Add(face);}
            unsigned contacts=0;
            NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> boundaries;
            TopExp::MapShapesAndAncestors(result.shape,TopAbs_EDGE,TopAbs_FACE,boundaries);
            for(int i=1;i<=boundaries.Extent();++i) {
                const auto edge=TopoDS::Edge(boundaries.FindKey(i));if(BRep_Tool::Degenerated(edge))continue;
                const auto& faces=boundaries.FindFromIndex(i);
                require(faces.Size()==2,"Toroidal runout has an open or non-manifold edge");
                auto it=faces.cbegin();const auto a=TopoDS::Face(*it++),b=TopoDS::Face(*it);
                if(treatments.Contains(a)==treatments.Contains(b))continue;
                require(face_normal_on_edge(a,edge).Dot(face_normal_on_edge(b,edge))>1.-1.e-7,
                    "Toroidal runout is not tangent to its support");++contacts;
            }
            require(contacts>=6,"Toroidal runout lost tangent boundaries");
            const auto actual=volume(result.shape);
            if(radius==3.&&!reverse)paired_volume=actual;
            require(actual>volume(input),"Concave toroidal runout did not add material");
            if(expected)near(actual,*expected,"Toroidal runout depends on selection order");else expected=actual;
            std::ostringstream after;BRepTools::Write(input,after);
            require(original.str()==after.str(),"Toroidal runout mutated its input geometry");
            std::stringstream archive;BRepTools::Write(result.shape,archive);
            TopoDS_Shape reopened;BRep_Builder builder;BRepTools::Read(reopened,archive,builder);
            require(BRepCheck_Analyzer(reopened,true,false,true).IsValid(),"Toroidal runout did not reopen");
            near(volume(reopened),actual,"Toroidal runout changed volume after reopening");
            BRepAlgoAPI_Cut hole(reopened,BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0,0,-40),gp_Dir(0,0,1)),5,80).Shape());
            require(hole.IsDone()&&BRepCheck_Analyzer(hole.Shape(),true,false,true).IsValid(),
                "Toroidal runout broke a downstream hole");
        }
    }
    if(paired_volume) {
        gp_Trsf translation;translation.SetTranslation(gp_Vec(200,0,0));
        BRepBuilderAPI_Transform moved(input,translation,true);
        TopoDS_Compound pair;BRep_Builder builder;builder.MakeCompound(pair);
        builder.Add(pair,input);builder.Add(pair,moved.Shape());
        auto selected=route;
        for(const auto& edge:route)selected.push_back(TopoDS::Edge(moved.ModifiedShape(edge)));
        const std::array counts{route.size(),route.size()};
        std::ostringstream before;BRepTools::Write(pair,before);
        std::string repeated;
        for(int pass=0;pass<2;++pass) {
            const auto result=occt_planar_edge_fillet(pair,selected,3.,1.e-7,{},
                OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,counts);
            require(result.metrics.cutter_solids==2&&result.fillet_faces.size()==selected.size()&&
                std::ranges::all_of(result.fillet_faces,[](const auto& faces){return !faces.empty();}),
                "Independent rolling routes lost their authored ancestry");
            require(BRepCheck_Analyzer(result.shape,true,false,true).IsValid(),"Parallel rolling result is invalid");
            near(volume(result.shape),2.* *paired_volume,"Independent rolling routes changed material");
            std::ostringstream after,archive;BRepTools::Write(pair,after);BRepTools::Write(result.shape,archive);
            require(before.str()==after.str(),"Parallel rolling preparation changed its input");
            if(pass)require(repeated==archive.str(),"Parallel rolling result is nondeterministic");
            repeated=archive.str();
        }
    }
}

// A tilted rectangular boss ends on a horizontal base. The two
// concave rim fillets must roll around the convex longitudinal one.
void verify_inclined_boss(double x,double y) {
    const gp_Vec u(std::cos(x),0.,-std::sin(x));
    const gp_Vec v(-std::sin(x)*std::sin(y),std::cos(y),-std::cos(x)*std::sin(y));
    const gp_Vec axis=u.Crossed(v);
    const gp_Pnt origin(0,0,0);
    const auto q=origin.Translated(-25.*axis);
    const std::array p{q,q.Translated(96.*u),q.Translated(96.*u+68.*v),q.Translated(68.*v)};
    BRepBuilderAPI_MakeWire wire;
    for(std::size_t i=0;i<p.size();++i)
        wire.Add(BRepBuilderAPI_MakeEdge(p[i],p[(i+1)%p.size()]).Edge());
    const auto boss=BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(wire.Wire()).Face(),
        68.*axis).Shape();
    const auto body=BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(gp_Pnt(-30,-30,-70),
        gp_Pnt(150,120,0)).Shape(),boss).Shape();
    auto edges=edges_at_point(body,origin);
    require(edges.size()==3,"Missing inclined shoulder edges");
    constexpr double radius=7.;
    const auto reference=reference_fillet(body,edges,radius);
    const gp_Lin cylinder(origin.Translated(radius*(u+v)),gp_Dir(axis));
    for(bool reverse:{false,true}) {
        if(reverse)std::reverse(edges.begin(),edges.end());
        std::vector<zima::kernel::OcctPlanarEdgeEndFaces> ends(3);
        for(int i=0;i<3;++i) {
            TopoDS_Vertex a,b;
            TopExp::Vertices(edges[i],a,b,false);
            const bool start=BRep_Tool::Pnt(a).Distance(origin)<1.e-7;
            ends[i].rounded_first=start;
            ends[i].rounded_last=!start;
            ends[i].automatic_first=!start;
            ends[i].automatic_last=start;
        }
        const std::array<std::size_t,3> routes{1,1,1};
        const auto result=zima::kernel::occt_planar_edge_fillet(body,edges,radius,
            1.e-7,ends,zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,routes);
        require(BRepCheck_Analyzer(result.shape,true,true,false).IsValid(),
            "Invalid inclined shoulder Fillet");
        near(volume(result.shape),volume(reference),"Inclined shoulder volume differs from OCCT");
        near(area(result.shape),area(reference),"Inclined shoulder area differs from OCCT");
        int patches=0;
        for(TopExp_Explorer it(result.shape,TopAbs_FACE);it.More();it.Next()) {
            const auto face=TopoDS::Face(it.Current());
            require(area(face)>1.e-5,"Inclined shoulder left a sliver");
            const BRepAdaptor_Surface surface(face);
            if(surface.GetType()!=GeomAbs_BezierSurface)continue;
            ++patches;
            for(const auto& edge:edges)
                require(std::ranges::any_of(result.Generated(edge),[&](const auto& f) {
                    return f.IsSame(face);
                }),"Inclined shoulder lost its shared surface ancestry");
            for(double s:{0.,.17,.5,.89,1.}) {
                const auto floor=surface.Value(s,0.);
                const auto side=surface.Value(s,1.);
                const auto center=floor.Translated(gp_Vec(0,0,radius));
                require(std::abs(floor.Z())<1.e-7&&
                        std::abs(cylinder.Distance(center)-2.*radius)<1.e-7&&
                        std::abs(cylinder.Distance(side)-radius)<1.e-7,
                    "Rolling contacts left the plane or cylinder");
                for(double t:{0.,.23,.5,.74,1.}) {
                    gp_Pnt point;
                    gp_Vec ds,dt;
                    surface.D1(s,t,point,ds,dt);
                    const gp_Vec radial(center,point);
                    require(std::abs(radial.Magnitude()-radius)<1.e-7&&
                            std::abs(radial.Dot(ds.Normalized()))<1.e-7&&
                            std::abs(radial.Dot(dt.Normalized()))<1.e-7,
                        "Inclined patch is not tangent to its rolling ball");
                }
            }
        }
        require(patches==1,"Missing or split inclined shoulder patch");
    }
}

#include "cylindrical_slot_fillet_tests.inc"

} // namespace

#include "oversized_fillet_corner_fixture.hpp"

int main() try {
    constexpr double tilt=5.*std::numbers::pi/180.;
    verify_inclined_boss(tilt,tilt);
    verify_inclined_boss(-tilt,-tilt);
    verify_inclined_boss(tilt,0.);
    verify_cylindrical_slot_fillet();
    if(std::getenv("ZIMA_VERIFY_CYLINDRICAL_SLOT")){std::cout<<"Cylindrical slot Fillet matrix passed\n";return 0;}
    verify_closed_oblique_round_route();
    if(std::getenv("ZIMA_VERIFY_CLOSED_OBLIQUE_ROUTE")){std::cout<<"Closed oblique support joins passed\n";return 0;}
    verify_oversized_fillet_corners();
    if(std::getenv("ZIMA_VERIFY_OVERSIZED_FILLET")){std::cout<<"Oversized corner matrix passed\n";return 0;}
    // Separate reproduction of the remaining positive-gap contact-trim issue.
    // Keep its exact assertions; it is not covered by the negative residual fix.
    if(std::getenv("ZIMA_VERIFY_TOROIDAL_POSITIVE_RESIDUAL")){
        verify_toroidal_runouts(2.e-11);return 0;
    }
    if(std::getenv("ZIMA_VERIFY_TOROIDAL_RUNOUT")){
        verify_toroidal_runouts();verify_toroidal_runouts(-2.e-11);
        std::cout<<"Toroidal runout route passed\n";return 0;
    }
    verify_toroidal_runouts();
    verify_toroidal_runouts(-2.e-11);
    verify_tangent_boss_terminals();
    if(std::getenv("ZIMA_VERIFY_CYLINDRICAL_RIB_ROUTE")){verify_cylindrical_rib_route();std::cout<<"Cylindrical rib route passed\n";return 0;}
    verify_cylindrical_rib_route();
    if(std::getenv("ZIMA_VERIFY_OBLIQUE_ROUND_ROUTE")){verify_oblique_round_route();std::cout<<"Oblique rolling route passed\n";return 0;}
    verify_oblique_round_route();
    zima::test::verify_oblique_treatment_terminals(true);
    {
        std::cerr<<"fillet-test: box\n";
        const auto box=BRepPrimAPI_MakeBox(20,30,40).Shape();
        const auto vertical=vertical_edges(box,40);
        require(vertical.size()==4,
            "Box fixture did not expose four vertical edges");
        verify_result(box,{vertical.front()},3.);
        verify_result(box,vertical,2.);
        const auto origin_vertical=straight_edge_between(box,
            {0,0,0},{0,0,40});
        require(!origin_vertical.IsNull(),
            "Box fixture lost its origin vertical edge");
        const auto first_treatment=zima::kernel::occt_planar_edge_fillet(
            box,std::array{origin_vertical},3.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto approaching=straight_edge_between(first_treatment.shape,
            {3,0,0},{20,0,0});
        require(!approaching.IsNull(),
            "First outer Fillet lost its adjacent standalone edge");
        const auto exact_stop=zima::kernel::occt_planar_edge_fillet(
            first_treatment.shape,std::array{approaching},1.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto automatic_continue=zima::kernel::occt_planar_edge_fillet(
            first_treatment.shape,std::array{approaching},1.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(automatic_continue.shape,true,true,false).
                    IsValid()&&
                automatic_continue.analytic_removal_domains.size()==1&&
                automatic_continue.analytic_removal_domains.front().
                    axial_extension>1.0e-7,
            "Second subtractive Fillet did not continue through the earlier arc to its planar cap");
        require(volume(automatic_continue.shape)<
                volume(exact_stop.shape)-1.0e-6,
            "Second subtractive Fillet did not remove material through the earlier arc");
        const auto compound_approach=straight_edge_between(
            automatic_continue.shape,{0,3,0},{0,30,0});
        require(!compound_approach.IsNull(),
            "Two preceding Fillets lost the remaining compound-terminal edge");
        const auto compound_exact=zima::kernel::occt_planar_edge_fillet(
            automatic_continue.shape,std::array{compound_approach},1.,
            1.0e-7,{},zima::kernel::OcctPlanarEdgeFilletEndMode::
                Perpendicular);
        const auto compound_planar_stop=
            zima::kernel::occt_planar_edge_fillet(
                automatic_continue.shape,std::array{compound_approach},1.,
                1.0e-7,{},zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(compound_planar_stop.shape,true,true,
                    false).IsValid()&&
                compound_planar_stop.analytic_removal_domains.size()==1&&
                compound_planar_stop.analytic_removal_domains.front().
                    axial_extension>1.0e-7,
            "Third subtractive Fillet did not stop on the planar face beyond its compound curved terminal");
        require(volume(compound_planar_stop.shape)<
                volume(compound_exact.shape)-1.0e-6,
            "Third subtractive Fillet crossed its compound terminal without using the adjoining planar stop");
        const auto sequential_pocket=blind_pocket();
        const auto first_inner_edge=straight_edge_between(sequential_pocket,
            {9,9,18},{9,21,18});
        require(!first_inner_edge.IsNull(),
            "Sequential pocket fixture lost its first inner edge");
        const auto first_inner=zima::kernel::occt_planar_edge_fillet(
            sequential_pocket,std::array{first_inner_edge},3.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto approaching_inner=straight_edge_between(first_inner.shape,
            {12,9,18},{21,9,18});
        require(!approaching_inner.IsNull(),
            "First inner Fillet lost its adjacent standalone edge");
        const auto second_inner_exact=zima::kernel::occt_planar_edge_fillet(
            first_inner.shape,std::array{approaching_inner},1.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto second_inner=zima::kernel::occt_planar_edge_fillet(
            first_inner.shape,std::array{approaching_inner},1.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(second_inner.shape,true,true,false).IsValid()&&
                !second_inner.fillet_faces.empty()&&
                !second_inner.fillet_faces.front().empty(),
            "Second additive Fillet ending at an earlier radius is invalid");
        require(volume(second_inner.shape)<
                volume(second_inner_exact.shape)-1.0e-6,
            "Smaller additive Fillet was not trimmed by the preceding radius");
        require(second_inner.analytic_removal_domains.size()==1&&
                second_inner.analytic_removal_domains.front().
                    axial_extension>1.0e-7,
            "Smaller additive Fillet did not reach its curved terminal intersection");
        require(second_inner.analytic_removal_domains.front().
                    axial_extension<=4.+1.0e-6,
            "Remote cap pulled the smaller additive Fillet beyond its local profile span");
        for(const double radius:{4.,6.}) {
            const auto large_inner_exact=
                zima::kernel::occt_planar_edge_fillet(
                    first_inner.shape,std::array{approaching_inner},radius,
                    1.0e-7,{},zima::kernel::OcctPlanarEdgeFilletEndMode::
                        Perpendicular);
            const auto large_inner_curved=
                zima::kernel::occt_planar_edge_fillet(
                    first_inner.shape,std::array{approaching_inner},radius,
                    1.0e-7,{},zima::kernel::OcctPlanarEdgeFilletEndMode::
                        AutomaticBodyEnvelope);
            require(BRepCheck_Analyzer(large_inner_curved.shape,true,true,
                        false).IsValid()&&
                    volume(large_inner_curved.shape)<
                        volume(large_inner_exact.shape)-1.0e-6,
                "Large additive Fillet was not clipped exactly by the preceding radius");
            require(large_inner_curved.analytic_removal_domains.size()==1&&
                    large_inner_curved.analytic_removal_domains.front().
                        axial_extension<=4.*radius+1.0e-6,
                "Remote cap pulled the large additive Fillet beyond its local profile span");
        }
        const std::array connected_route{std::size_t{2}};
        const auto split_outer=split_outer_prism();
        const auto split_outer_vertical=straight_edge_between(split_outer,
            {0,0,0},{0,0,40});
        require(!split_outer_vertical.IsNull(),
            "Split outer prism lost its first Fillet edge");
        const auto first_split_outer=
            zima::kernel::occt_planar_edge_fillet(split_outer,
                std::array{split_outer_vertical},3.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const std::array split_outer_route{
            straight_edge_between(first_split_outer.shape,
                {3,0,0},{10,0,0}),
            straight_edge_between(first_split_outer.shape,
                {10,0,0},{20,0,0})};
        require(std::ranges::none_of(split_outer_route,
                [](const auto& edge){return edge.IsNull();}),
            "Earlier outer Fillet lost its connected split route");
        const auto split_outer_exact=
            zima::kernel::occt_planar_edge_fillet(first_split_outer.shape,
                split_outer_route,1.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,
                connected_route);
        const auto split_outer_automatic=
            zima::kernel::occt_planar_edge_fillet(first_split_outer.shape,
                split_outer_route,1.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,connected_route);
        require(BRepCheck_Analyzer(split_outer_automatic.shape,true,true,
                    false).IsValid()&&
                split_outer_automatic.analytic_removal_domains.size()==
                    split_outer_route.size()&&
                std::ranges::all_of(
                    split_outer_automatic.analytic_removal_domains,
                    [](const auto& domain) {
                        return domain.axial_extension>1.0e-7;
                    }),
            "Connected subtractive Fillet route did not continue through the earlier arc");
        near(volume(split_outer_exact.shape),volume(exact_stop.shape),
            "Splitting a subtractive Fillet route changed its exact-stop volume");
        near(area(split_outer_exact.shape),area(exact_stop.shape),
            "Splitting a subtractive Fillet route changed its exact-stop area");
        near(volume(split_outer_automatic.shape),
            volume(automatic_continue.shape),
            "Connected subtractive Fillet route changed continuation volume");
        near(area(split_outer_automatic.shape),area(automatic_continue.shape),
            "Connected subtractive Fillet route changed continuation area");

        const auto split_inner=split_blind_pocket();
        const auto split_inner_vertical=straight_edge_between(split_inner,
            {9,9,18},{9,21,18});
        require(!split_inner_vertical.IsNull(),
            "Split inner prism lost its first Fillet edge");
        const auto first_split_inner=
            zima::kernel::occt_planar_edge_fillet(split_inner,
                std::array{split_inner_vertical},3.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const std::array split_inner_route{
            straight_edge_between(first_split_inner.shape,
                {12,9,18},{15,9,18}),
            straight_edge_between(first_split_inner.shape,
                {15,9,18},{21,9,18})};
        require(std::ranges::none_of(split_inner_route,
                [](const auto& edge){return edge.IsNull();}),
            "Earlier inner Fillet lost its connected split route");
        const auto split_inner_exact=
            zima::kernel::occt_planar_edge_fillet(first_split_inner.shape,
                split_inner_route,1.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,
                connected_route);
        const auto split_inner_automatic=
            zima::kernel::occt_planar_edge_fillet(first_split_inner.shape,
                split_inner_route,1.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,connected_route);
        require(BRepCheck_Analyzer(split_inner_automatic.shape,true,true,
                    false).IsValid()&&
                split_inner_automatic.analytic_removal_domains.size()==
                    split_inner_route.size()&&
                std::ranges::all_of(
                    split_inner_automatic.analytic_removal_domains,
                    [](const auto& domain) {
                        return domain.axial_extension>1.0e-7;
                    }),
            "Connected additive Fillet route did not reach its curved terminal intersection");
        near(volume(split_inner_automatic.shape),volume(second_inner.shape),
            "Splitting an additive Fillet route changed its curved terminal volume");
        near(area(split_inner_automatic.shape),area(second_inner.shape),
            "Splitting an additive Fillet route changed its curved terminal area");
        near(volume(split_inner_exact.shape),volume(second_inner_exact.shape),
            "Splitting an additive Fillet route changed its exact-stop volume");
        near(area(split_inner_exact.shape),area(second_inner_exact.shape),
            "Splitting an additive Fillet route changed its exact-stop area");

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
            "Split cylindrical envelope fixture failed");
        BRepAlgoAPI_Cut notched_cylinder(split_cylinder.Shape(),
            BRepPrimAPI_MakeBox(gp_Pnt(-10.,0.,50.),
                gp_Pnt(10.,120.,110.)).Shape());
        notched_cylinder.SetNonDestructive(true);
        notched_cylinder.Build();
        require(notched_cylinder.IsDone()&&
                BRepCheck_Analyzer(notched_cylinder.Shape(),true,true,
                    false).IsValid(),
            "Split cylindrical Fillet terminal fixture failed");
        const double circle_end=std::sqrt(100.*100.-10.*10.);
        const auto cylinder_route=straight_edge_between(
            notched_cylinder.Shape(),{-10.,0.,50.},
            {-10.,circle_end,50.},1.0e-6);
        require(!cylinder_route.IsNull(),
            "Split cylindrical terminal lost its concave route edge");
        const auto flat_cylinder_stop=
            zima::kernel::occt_planar_edge_fillet(
                notched_cylinder.Shape(),std::array{cylinder_route},8.,
                1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto curved_cylinder_stop=
            zima::kernel::occt_planar_edge_fillet(
                notched_cylinder.Shape(),std::array{cylinder_route},8.,
                1.0e-7,{},zima::kernel::
                    OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(curved_cylinder_stop.shape,true,true,
                    false).IsValid()&&
                curved_cylinder_stop.analytic_removal_domains.size()==1&&
                curved_cylinder_stop.analytic_removal_domains.front().
                    axial_extension>1.0e-7&&
                volume(curved_cylinder_stop.shape)>
                    volume(flat_cylinder_stop.shape)+1.0e-6,
            "Additive Fillet did not follow its split cylindrical terminal");
        BRepAlgoAPI_Cut outside_cylinder(curved_cylinder_stop.shape,
            cylinder_envelope);
        outside_cylinder.SetNonDestructive(true);
        outside_cylinder.Build();
        require(outside_cylinder.IsDone()&&
                volume(outside_cylinder.Shape())<=1.0e-6,
            "Split cylindrical terminal let additive Fillet escape its Body envelope");
        BRepAlgoAPI_Cut single_notched_cylinder(cylinder_envelope,
            BRepPrimAPI_MakeBox(gp_Pnt(-10.,0.,50.),
                gp_Pnt(10.,120.,110.)).Shape());
        single_notched_cylinder.SetNonDestructive(true);
        single_notched_cylinder.Build();
        require(single_notched_cylinder.IsDone()&&
                BRepCheck_Analyzer(single_notched_cylinder.Shape(),true,
                    true,false).IsValid(),
            "Single cylindrical Fillet terminal fixture failed");
        const auto single_cylinder_route=straight_edge_between(
            single_notched_cylinder.Shape(),{-10.,0.,50.},
            {-10.,circle_end,50.},1.0e-6);
        require(!single_cylinder_route.IsNull(),
            "Single cylindrical terminal lost its concave route edge");
        const auto single_flat=zima::kernel::occt_planar_edge_fillet(
            single_notched_cylinder.Shape(),
            std::array{single_cylinder_route},8.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto single_curved=zima::kernel::occt_planar_edge_fillet(
            single_notched_cylinder.Shape(),
            std::array{single_cylinder_route},8.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(single_curved.shape,true,true,false).
                    IsValid()&&
                single_curved.analytic_removal_domains.size()==1&&
                single_curved.analytic_removal_domains.front().
                    axial_extension>1.0e-7&&
                volume(single_curved.shape)>volume(single_flat.shape)+1.0e-6,
            "Additive Fillet did not reach its single cylindrical terminal");
        BRepAlgoAPI_Cut outside_single(single_curved.shape,
            cylinder_envelope);
        outside_single.SetNonDestructive(true);
        outside_single.Build();
        require(outside_single.IsDone()&&
                volume(outside_single.Shape())<=1.0e-6,
            "Single cylindrical terminal let additive Fillet escape its Body envelope");
        BRepAlgoAPI_Common convex_cylinder_terminal(cylinder_envelope,
            BRepPrimAPI_MakeBox(gp_Pnt(-10.,0.,50.),
                gp_Pnt(10.,120.,100.)).Shape());
        convex_cylinder_terminal.SetNonDestructive(true);
        convex_cylinder_terminal.Build();
        require(convex_cylinder_terminal.IsDone()&&
                BRepCheck_Analyzer(convex_cylinder_terminal.Shape(),true,
                    true,false).IsValid(),
            "Subtractive cylindrical Fillet terminal fixture failed");
        const auto convex_cylinder_route=straight_edge_between(
            convex_cylinder_terminal.Shape(),{-10.,0.,50.},
            {-10.,circle_end,50.},1.0e-6);
        require(!convex_cylinder_route.IsNull(),
            "Subtractive cylindrical terminal lost its Fillet route edge");
        const auto convex_flat=zima::kernel::occt_planar_edge_fillet(
            convex_cylinder_terminal.Shape(),
            std::array{convex_cylinder_route},8.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        const auto convex_automatic=zima::kernel::occt_planar_edge_fillet(
            convex_cylinder_terminal.Shape(),
            std::array{convex_cylinder_route},8.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(convex_automatic.shape,true,true,false).
                    IsValid()&&
                convex_automatic.analytic_removal_domains.size()==1&&
                convex_automatic.analytic_removal_domains.front().
                    axial_extension>1.0e-7&&
                volume(convex_automatic.shape)<
                    volume(convex_flat.shape)-1.0e-6,
            "Subtractive Fillet did not reach its cylindrical Body envelope");
        constexpr double split_axis_delta=2.2e-8;
        const auto upper_cylinder=BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(split_axis_delta,-split_axis_delta,50.),
                gp_Dir(0.,0.,1.)),100.-split_axis_delta,50.).Shape();
        BRepAlgoAPI_Common upper_cap(upper_cylinder,
            BRepPrimAPI_MakeBox(gp_Pnt(-10.,0.,50.),
                gp_Pnt(10.,120.,100.)).Shape());
        upper_cap.SetNonDestructive(true);
        upper_cap.Build();
        require(upper_cap.IsDone()&&!upper_cap.Shape().IsNull(),
            "Split subtractive cylindrical cap fixture failed");
        BRepAlgoAPI_Fuse stepped_cylinder(
            BRepPrimAPI_MakeCylinder(100.,50.).Shape(),upper_cap.Shape());
        stepped_cylinder.SetNonDestructive(true);
        stepped_cylinder.SetFuzzyValue(1.0e-7);
        stepped_cylinder.Build();
        require(stepped_cylinder.IsDone()&&
                BRepCheck_Analyzer(stepped_cylinder.Shape(),true,true,
                    false).IsValid(),
            "Split subtractive cylindrical Body fixture failed");
        const auto split_circle_end=[&](double x) {
            const auto radius=100.-split_axis_delta;
            return -split_axis_delta+std::sqrt(radius*radius-
                (x-split_axis_delta)*(x-split_axis_delta));
        };
        const auto top_route=straight_edge_between(
            stepped_cylinder.Shape(),{10.,0.,100.},
            {10.,split_circle_end(10.),100.},1.0e-6);
        require(!top_route.IsNull(),
            "Split cylindrical Body lost its preceding top Fillet route");
        const auto top_result=zima::kernel::occt_planar_edge_fillet(
            stepped_cylinder.Shape(),std::array{top_route},7.,1.0e-7,
            {},zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(top_result.shape,true,true,false).IsValid(),
            "Split cylindrical Body preceding top Fillet is invalid");
        const auto vertical_route=straight_edge_between(top_result.shape,
            {-10.,split_circle_end(-10.),50.},
            {-10.,split_circle_end(-10.),100.},1.0e-6);
        require(!vertical_route.IsNull(),
            "Split cylindrical Body lost its preceding vertical Fillet route");
        const auto vertical_result=zima::kernel::occt_planar_edge_fillet(
            top_result.shape,std::array{vertical_route},5.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(vertical_result.shape,true,true,false).
                    IsValid(),
            "Split cylindrical Body preceding vertical Fillet is invalid");
        const auto stepped_route=straight_edge_between(
            vertical_result.shape,{10.,0.,50.},
            {10.,split_circle_end(10.),50.},1.0e-6);
        require(!stepped_route.IsNull(),
            "Split subtractive cylindrical Body lost its Fillet route");
        const auto stepped_result=zima::kernel::occt_planar_edge_fillet(
            vertical_result.shape,std::array{stepped_route},8.,1.0e-7,
            {},zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);
        require(BRepCheck_Analyzer(stepped_result.shape,true,true,false).
                    IsValid(),
            "Split subtractive cylindrical Body Fillet is invalid");
        int envelope_faces{};
        for(TopExp_Explorer item(stepped_result.shape,TopAbs_FACE);
                item.More();item.Next()) {
            const auto face=TopoDS::Face(item.Current());
            const BRepAdaptor_Surface surface(face,true);
            if(surface.GetType()==GeomAbs_Cylinder&&
               std::abs(surface.Cylinder().Radius()-100.)<=1.0e-7)
                ++envelope_faces;
        }
        require(envelope_faces==1,
            "Split cylindrical terminal retained a Fillet tongue or seam");
        {
            constexpr double radius=155.8742402501563;
            constexpr double half_width=26.743279707381134;
            constexpr double chord_depth=153.56293746816556;
            constexpr double level=50.;
            const auto stacked=stacked_cylindrical_segment(radius,
                half_width,chord_depth,level);
            const std::array side_edges{
                straight_edge_between(stacked,
                    {half_width,0.,2.*level},
                    {half_width,-chord_depth,2.*level},1.0e-6),
                straight_edge_between(stacked,
                    {-half_width,-chord_depth,2.*level},
                    {-half_width,0.,2.*level},1.0e-6)};
            require(std::ranges::none_of(side_edges,
                    [](const auto& edge){return edge.IsNull();}),
                "Stacked cylindrical fixture lost its first two routes");
            const std::array independent_side_routes{
                std::size_t{1},std::size_t{1}};
            const auto side_rounds=zima::kernel::occt_planar_edge_fillet(
                stacked,side_edges,11.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,independent_side_routes);
            const auto on_front=[](const TopoDS_Edge& edge) {
                const BRepAdaptor_Curve curve(edge);
                for(const double fraction:{0.,.5,1.}) {
                    const auto point=curve.Value(std::lerp(
                        curve.FirstParameter(),curve.LastParameter(),
                        fraction));
                    if(std::abs(point.Y())>1.0e-6||point.Z()<50.-1.0e-6)
                        return false;
                }
                return true;
            };
            const auto upper_route=edge_path_with_count(side_rounds.shape,
                {-half_width,0.,level},{half_width,0.,level},5,
                on_front);
            require(upper_route.size()==5,
                "Stacked cylindrical fixture lost its five-edge upper route");
            const std::array upper_route_count{std::size_t{5}};
            const auto upper_round=zima::kernel::occt_planar_edge_fillet(
                side_rounds.shape,upper_route,10.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,upper_route_count);
            const auto on_level=[](const TopoDS_Edge& edge) {
                const BRepAdaptor_Curve curve(edge);
                for(const double fraction:{0.,.5,1.}) {
                    const auto point=curve.Value(std::lerp(
                        curve.FirstParameter(),curve.LastParameter(),
                        fraction));
                    if(std::abs(point.Z()-50.)>1.0e-6||
                       point.Y()>1.0e-6||
                       std::abs(point.X())>26.7432808)
                        return false;
                }
                return true;
            };
            const auto lower_route=edge_path_with_count(upper_round.shape,
                {-half_width,-chord_depth,level},
                {half_width,-chord_depth,level},5,on_level);
            require(lower_route.size()==5,
                "Stacked cylindrical fixture lost its five-edge lower route");
            const std::array lower_route_count{std::size_t{5}};
            for(const double treatment_radius:{4.,8.,9.,10.,11.,12.,14.,18.}) {
                const auto final_round=zima::kernel::occt_planar_edge_fillet(
                    upper_round.shape,lower_route,treatment_radius,1.0e-7,{},
                    zima::kernel::OcctPlanarEdgeFilletEndMode::
                        AutomaticBodyEnvelope,lower_route_count);
                require(BRepCheck_Analyzer(final_round.shape,true,true,false).
                            IsValid()&&
                        final_round.metrics.cutter_solids==1&&
                        final_round.fillet_faces.size()==lower_route.size()&&
                        std::ranges::all_of(final_round.fillet_faces,
                            [](const auto& faces){return !faces.empty();}),
                    "Five-edge cylindrical-terminal Fillet failed its radius sweep");
                BRepAlgoAPI_Cut outside(final_round.shape,
                    BRepPrimAPI_MakeCylinder(radius,2.*level).Shape());
                outside.SetNonDestructive(true);
                outside.Build();
                require(outside.IsDone()&&volume(outside.Shape())<=1.0e-5,
                    "Five-edge cylindrical-terminal Fillet radius sweep escaped its Body envelope");
                BRepAlgoAPI_Cut removed(upper_round.shape,final_round.shape);
                removed.SetNonDestructive(true);
                removed.SetFuzzyValue(1.0e-7);
                removed.Build();
                BRepAlgoAPI_Cut added(final_round.shape,upper_round.shape);
                added.SetNonDestructive(true);
                added.SetFuzzyValue(1.0e-7);
                added.Build();
                require(removed.IsDone()&&added.IsDone()&&
                        !removed.Shape().IsNull()&&!added.Shape().IsNull(),
                    "Five-edge terminal Fillet has no measurable changed region");
                const double removed_volume=volume(removed.Shape());
                const double added_volume=volume(added.Shape());
                const auto& changed=removed_volume>=added_volume
                    ?removed.Shape():added.Shape();
                Bnd_Box changed_bounds;
                BRepBndLib::Add(changed,changed_bounds);
                require(!changed_bounds.IsVoid(),
                    "Five-edge terminal Fillet changed no material");
                double x_min{},y_min{},z_min{},x_max{},y_max{},z_max{};
                changed_bounds.Get(x_min,y_min,z_min,x_max,y_max,z_max);
                require(y_min>=-chord_depth-1.0e-5,
                    "Five-edge terminal Fillet extended past its real edge endpoints");
            }
        }
        TopoDS_Edge adjacent;
        for(TopExp_Explorer item(box,TopAbs_EDGE);item.More();item.Next()) {
            const auto candidate=TopoDS::Edge(item.Current());
            if(!candidate.IsSame(vertical.front())&&
               shares_endpoint(candidate,vertical.front())) {
                adjacent=candidate;break;
            }
        }
        require(!adjacent.IsNull(),
            "Box fixture did not expose an adjacent edge");
        const std::array selected{vertical.front(),adjacent};
        const std::array independent_routes{
            std::size_t{1},std::size_t{1}};
        const auto independent=zima::kernel::occt_planar_edge_fillet(
            box,selected,2.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,
            independent_routes);
        require(independent.history&&
                BRepCheck_Analyzer(independent.shape,true,true,false).IsValid(),
            "Custom planar Fillet merged independent routes at one endpoint");
        bool joined_rejected=false;
        try {
            const std::array joined_route{std::size_t{2}};
            static_cast<void>(zima::kernel::occt_planar_edge_fillet(
                box,selected,2.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,
                joined_route));
        } catch(const std::exception&) {
            joined_rejected=true;
        }
        require(joined_rejected,
            "Custom planar Fillet accepted a non-tangent joined route");
        const auto outer_node=edges_at_point(box,{0,0,0});
        require(outer_node.size()==3,
            "Box fixture lost its three-branch outer node");
        verify_node(box,std::vector<TopoDS_Edge>(
            outer_node.begin(),outer_node.begin()+2),2.,
            "Two-branch outer ZIMA Fillet node is invalid",true);
        verify_node(box,outer_node,2.,
            "Three-branch outer ZIMA Fillet node is invalid");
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
            "Staggered-box ZIMA Fillet shoulder node is invalid",true);
        // Both authored node choices must remain available after preview
        // isolation/Boolean optimizations, independently of route order.
        const double shoulder_input_volume=volume(stepped);
        std::array<double,2> node_volumes{};
        for(int reverse=0;reverse<2;++reverse) {
            if(reverse)std::ranges::reverse(shoulder_node);
            for(int arc=0;arc<2;++arc) {
                std::array<zima::kernel::OcctPlanarEdgeEndFaces,2> ends{};
                for(auto& end:ends) {
                    end.rounded_first=end.rounded_last=true;
                    end.arc_first=end.arc_last=arc!=0;
                }
                const auto changed=zima::kernel::occt_planar_edge_fillet(
                    stepped,shoulder_node,2.,1.0e-7,ends,
                    zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,
                    independent_routes);
                require(BRepCheck_Analyzer(changed.Shape()).IsValid()&&
                        BRepCheck_Analyzer(stepped).IsValid(),
                    "Authored spike/arc preview damaged its result or input");
                near(volume(stepped),shoulder_input_volume,
                    "Authored node preview changed shared input volume");
                if(reverse)near(volume(changed.Shape()),node_volumes[arc],
                    "Authored spike/arc depends on route order");
                else node_volumes[arc]=volume(changed.Shape());
            }
        }
        require(std::abs(node_volumes[0]-node_volumes[1])>1.0e-6,
            "Authored spike and rounded arc silently became the same node");
        {
            const auto oblique_prism=polygon_prism({{10,10,10},{40,10,10},
                {50,35,10},{15,35,10}},10,"Oblique fixture failed");
            BRepAlgoAPI_Fuse oblique_fuse(BRepPrimAPI_MakeBox(60,60,10).Shape(),
                oblique_prism);
            oblique_fuse.Build();
            require(oblique_fuse.IsDone(),"Oblique fuse failed");
            const auto oblique_shape=oblique_fuse.Shape();
            auto top_edges=edges_at_point(oblique_shape,{10,10,20});
            std::erase_if(top_edges,[](const auto& edge) {
                const BRepAdaptor_Curve curve(edge);
                const auto a=curve.Value(curve.FirstParameter());
                const auto b=curve.Value(curve.LastParameter());
                return std::abs(a.Z()-b.Z())>1.0e-9||
                    std::abs(std::abs(a.X()-b.X())-30.)>1.0e-6;
            });
            require(top_edges.size()==1,"Oblique top edge missing");
            const auto reference=reference_fillet(oblique_shape,top_edges,2.);
            const auto custom=zima::kernel::occt_planar_edge_fillet(
                oblique_shape,top_edges,2.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope);
            near(volume(custom.shape),volume(reference),
                "Automatic Fillet end at an oblique wall differs from OCCT");
        }
        const auto mixed_node=edges_at_point(stepped,{5,5,10});
        require(mixed_node.size()==3,
            "Staggered-box fixture lost its mixed shoulder node");
        std::vector<std::size_t> mixed_routes(mixed_node.size(),1);
        const auto mixed=zima::kernel::occt_planar_edge_fillet(stepped,
            mixed_node,2.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular,
            mixed_routes);
        const auto mixed_reference=reference_fillet(stepped,mixed_node,2.);
        require(BRepCheck_Analyzer(mixed.shape,true,true,false).IsValid(),
            "Mixed inner/outer ZIMA Fillet node is invalid");
        require(std::abs(volume(mixed.shape)-volume(mixed_reference))<
                    1.0e-4*volume(mixed_reference),
            "Mixed inner/outer ZIMA Fillet node volume differs from OCCT");
        require(std::abs(area(mixed.shape)-area(mixed_reference))<
                    1.0e-4*area(mixed_reference),
            "Mixed inner/outer ZIMA Fillet node area differs from OCCT");
    }
    {
        std::cerr<<"fillet-test: intersected planar and curved terminal\n";
        constexpr double first_max_x=127.9321060180664;
        constexpr double first_max_y=71.57828521728516;
        constexpr double second_min_x=60.8201789855957;
        constexpr double second_min_y=30.876144409179688;
        constexpr double second_max_x=157.75961303710938;
        constexpr double second_max_y=116.47491455078125;
        BRepAlgoAPI_Fuse stacked(
            BRepPrimAPI_MakeBox(gp_Pnt(0.,0.,0.),
                gp_Pnt(first_max_x,first_max_y,50.)).Shape(),
            BRepPrimAPI_MakeBox(gp_Pnt(second_min_x,second_min_y,50.),
                gp_Pnt(second_max_x,second_max_y,100.)).Shape());
        stacked.SetNonDestructive(true);
        stacked.SetFuzzyValue(1.0e-7);
        stacked.Build();
        require(stacked.IsDone()&&!stacked.Shape().IsNull()&&
                BRepCheck_Analyzer(stacked.Shape(),true,true,false).IsValid(),
            "Intersected-terminal stacked-box fixture failed");

        const std::array first_edges{
            straight_edge_between(stacked.Shape(),
                {second_min_x,second_min_y,50.},
                {first_max_x,second_min_y,50.}),
            straight_edge_between(stacked.Shape(),
                {second_min_x,first_max_y,50.},
                {second_min_x,second_min_y,50.})};
        require(std::ranges::none_of(first_edges,
                [](const auto& edge){return edge.IsNull();}),
            "Intersected-terminal fixture lost its first Fillet routes");
        const std::array separate_routes{std::size_t{1},std::size_t{1}};
        const auto first=zima::kernel::occt_planar_edge_fillet(
            stacked.Shape(),first_edges,5.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope,separate_routes);
        const auto short_end=straight_edge_between(first.Shape(),
            {second_min_x,first_max_y,50.},{second_min_x,first_max_y,55.});
        require(!short_end.IsNull(),"Large-radius terminal fixture lost its short edge");
        const auto forbidden_cylinder=BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(second_min_x-5.,first_max_y-30.,55.),gp_Dir(0,1,0)),5.,60.).Shape();
        double previous_change{};
        for(const double radius:{1.,3.,4.,5.,6.}) {
            const auto large=zima::kernel::occt_planar_edge_fillet(first.Shape(),
                std::array{short_end},radius,1.e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
            require(BRepCheck_Analyzer(large.Shape(),true,true,false).IsValid(),
                "Increasing radius invalidated the terminal Body");
            double changed_volume{};
            for(const bool removal:{false,true}) {
                BRepAlgoAPI_Cut change;
                change.SetArguments({removal?first.Shape():large.Shape()});
                change.SetTools({removal?large.Shape():first.Shape()});
                change.SetNonDestructive(true);change.Build();
                require(change.IsDone(),"Large-radius material comparison failed");
                changed_volume+=volume(change.Shape());
                BRepAlgoAPI_Common wrong_side;
                wrong_side.SetArguments({change.Shape()});wrong_side.SetTools({forbidden_cylinder});
                wrong_side.SetNonDestructive(true);wrong_side.Build();
                require(wrong_side.IsDone()&&volume(wrong_side.Shape())<1.e-6,
                    "Growing Fillet switched to the opposite side of its curved terminal");
            }
            require(changed_volume>previous_change+1.e-6,
                "Growing radius lost the main route component at its tangent cap");
            previous_change=changed_volume;
        }
        const auto second_edge=straight_edge_between(first.Shape(),
            {first_max_x,second_min_y,50.},
            {second_max_x,second_min_y,50.});
        require(!second_edge.IsNull(),
            "Intersected-terminal fixture lost its second Fillet route");
        const auto second=zima::kernel::occt_planar_edge_fillet(
            first.Shape(),std::array{second_edge},11.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);

        const gp_Pnt third_shared(first_max_x,second_min_y+11.,50.);
        const std::array third_route{
            circular_edge_between(second.Shape(),third_shared,
                {first_max_x,second_min_y,61.},11.),
            straight_edge_between(second.Shape(),third_shared,
                {first_max_x,first_max_y,50.})};
        require(std::ranges::none_of(third_route,
                [](const auto& edge){return edge.IsNull();}),
            "Intersected-terminal fixture lost its curved third Fillet route");
        const std::array connected_route{third_route.size()};
        const auto third=zima::kernel::occt_planar_edge_fillet(
            second.Shape(),third_route,4.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope,connected_route);

        // A new strip between two existing radii crosses periodic surface
        // seams at both ends. Its exact Boolean can be valid even when OCCT
        // cannot concatenate the resulting boundary pcurves during cleanup.
        const auto left_end=straight_edge_between(third.Shape(),
            {second_min_x,first_max_y,50.},{second_min_x,first_max_y,55.});
        require(!left_end.IsNull(),"Two-radius terminal fixture lost its left edge");
        const auto both_ends=zima::kernel::occt_planar_edge_fillet(
            third.Shape(),std::array{left_end},3.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
        const auto between=straight_edge_between(both_ends.Shape(),
            {second_min_x-3.,first_max_y,50.},{first_max_x+4.,first_max_y,50.},.002);
        require(!between.IsNull(),"Two-radius terminal fixture lost its connecting edge");
        for(const double radius:{1.,3.,5.}) {
            const auto strip=zima::kernel::occt_planar_edge_fillet(
                both_ends.Shape(),std::array{between},radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
            const auto repeated=zima::kernel::occt_planar_edge_fillet(
                both_ends.Shape(),std::array{TopoDS::Edge(between.Reversed())},radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope);
            require(strip.history&&!strip.fillet_faces.front().empty()&&
                    BRepCheck_Analyzer(strip.Shape(),true,true,false).IsValid()&&
                    BRepCheck_Analyzer(repeated.Shape(),true,true,false).IsValid(),
                "Fillet between existing radii failed its validated cleanup");
            require(volume(strip.Shape())>volume(both_ends.Shape())+1.e-6,
                "Fillet between existing radii omitted its additive strip");
            near(volume(strip.Shape()),volume(repeated.Shape()),
                "Two-radius terminal result depends on edge orientation");
            near(area(strip.Shape()),area(repeated.Shape()),
                "Two-radius terminal area depends on edge orientation");
        }

        const auto fourth_edge=straight_edge_between(third.Shape(),
            {second_min_x,first_max_y,50.},
            {first_max_x+4.,first_max_y,50.});
        require(!fourth_edge.IsNull(),
            "Intersected-terminal fixture lost its tested fourth Fillet route");
        const auto fourth=zima::kernel::occt_planar_edge_fillet(
            third.Shape(),std::array{fourth_edge},6.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope);
        require(fourth.history&&
                BRepCheck_Analyzer(fourth.Shape(),true,true,false).IsValid(),
            "Fillet clipped by intersected planar and curved terminals is invalid");
        const auto changed_volume_in=[&](const TopoDS_Shape& probe) {
            const auto one_side=[&](const TopoDS_Shape& left,
                    const TopoDS_Shape& right) {
                BRepAlgoAPI_Cut change(left,right);
                change.SetNonDestructive(true);
                change.Build();
                require(change.IsDone(),
                    "Intersected-terminal change comparison failed");
                BRepAlgoAPI_Common outside(change.Shape(),probe);
                outside.SetNonDestructive(true);
                outside.Build();
                require(outside.IsDone(),
                    "Intersected-terminal probe comparison failed");
                return volume(outside.Shape());
            };
            return one_side(third.Shape(),fourth.Shape())+
                one_side(fourth.Shape(),third.Shape());
        };
        const auto before_start=BRepPrimAPI_MakeBox(
            gp_Pnt(0.,first_max_y-8.,40.),
            gp_Pnt(second_min_x-1.0e-4,first_max_y+8.,60.)).Shape();
        const auto after_end=BRepPrimAPI_MakeBox(
            gp_Pnt(first_max_x+1.0e-4,first_max_y-8.,40.),
            gp_Pnt(second_max_x,first_max_y+8.,60.)).Shape();
        require(changed_volume_in(before_start)<=1.0e-7,
            "Automatic Fillet changed material before its multi-surface terminal");
        require(changed_volume_in(after_end)<=1.0e-7,
            "Automatic Fillet left a tail beyond its intersected planar and curved terminal");
    }
    // The apex of a triangular pocket has two non-perpendicular walls.
    // Test both material senses on exactly the same three outgoing rays.
    for(const double degrees:{60.,115.}) {
        const auto wedge=triangular_prism(degrees,30.,35.);
        const auto block=BRepPrimAPI_MakeBox(gp_Pnt(-40,-40,-10),80.,80.,40.).Shape();
        const auto pocket=BRepAlgoAPI_Cut(block,wedge).Shape();
        for(const auto& part:{wedge,pocket}) {
            const auto corner=edges_at_point(part,{0,0,0});
            require(corner.size()==3,"Missing triangular corner edges");
            verify_node(part,corner,2.,"Oblique three-branch Fillet failed");
        }
    }
    {
        // A four-way ridge above a re-entrant wall, including the three
        // non-right prism corners. Keep the floor sharp.
        for(double rise:{40.,25.}) {
            const std::array<gp_Pnt,5> pts{{{0,-50,0},{0,-50,80-rise},
                {50,-50,80},{100,-50,80},{100,-50,0}}};
            BRepBuilderAPI_MakeWire wire;
            for(std::size_t i=0;i<pts.size();++i)
                wire.Add(BRepBuilderAPI_MakeEdge(pts[i],pts[(i+1)%pts.size()]).Edge());
            const auto ramp=BRepPrimAPI_MakePrism(
                BRepBuilderAPI_MakeFace(wire.Wire()).Face(),gp_Vec(0,50,0)).Shape();
            BRepAlgoAPI_Fuse join(ramp,
                BRepPrimAPI_MakeBox(gp_Pnt(50,-100,0),50,50,80).Shape());
            join.SimplifyResult();
            const auto part=join.Shape();
            std::vector<TopoDS_Edge> edges;
            NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> map;
            TopExp::MapShapes(part,TopAbs_EDGE,map);
            for(int i=1;i<=map.Extent();++i) {
                const auto edge=TopoDS::Edge(map(i));
                const BRepAdaptor_Curve c(edge);
                if(c.Value(.5*(c.FirstParameter()+c.LastParameter())).Z()>1.e-7)
                    edges.push_back(edge);
            }
            require(edges.size()==14,"Wrong number of ridge edges");
            const std::vector<std::size_t> routes(edges.size(),1);
            double previous{};
            for(int pass=0;pass<2;++pass) {
                std::ranges::reverse(edges);
                const auto result=zima::kernel::occt_planar_edge_fillet(
                    part,edges,5.,1.e-7,{},
                    zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,routes);
                require(BRepCheck_Analyzer(result.Shape()).IsValid()&&
                    result.fillet_faces.size()==14,"Invalid ridge corner");
                if(pass)near(volume(result.Shape()),previous,"Ridge depends on selection order");
                previous=volume(result.Shape());
                // Centre of the sphere in simultaneous contact with both
                // offset planes and the cylinder concentric to the inner wall.
                const double t=rise/(50.+std::hypot(50.,rise));
                const gp_Pnt expected(50.+5.*t,-55.+5.*std::sqrt(4.-(1.+t)*(1.+t)),75.);
                int owners=0;
                for(const auto& faces:result.fillet_faces) {
                    require(!faces.empty(),"Lost ridge ancestry");
                    if(std::ranges::any_of(faces,[&](const auto& face) {
                        const BRepAdaptor_Surface s(face);
                        return s.GetType()==GeomAbs_Sphere&&
                            s.Sphere().Location().Distance(expected)<1.e-6&&
                            std::abs(s.Sphere().Radius()-5.)<1.e-7;
                    }))++owners;
                }
                require(owners==4,"Wrong ridge sphere or missing incident branch");
            }
        }
    }
    {
        std::cerr<<"fillet-test: wedge\n";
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
            "Non-right two-branch ZIMA Fillet node is invalid",true);
        const auto vertical=vertical_edges(wedge,35.);
        require(vertical.size()==3,
            "Wedge fixture did not expose three vertical edges");
        const auto origin=std::ranges::find_if(vertical,[](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto point=curve.Value(curve.FirstParameter());
            return std::abs(point.X())<1.0e-9&&
                std::abs(point.Y())<1.0e-9;
        });
        require(origin!=vertical.end(),
            "Wedge fixture lost its 60-degree edge");
        verify_result(wedge,{*origin},2.5);
    }
    {
        std::cerr<<"fillet-test: concave\n";
        const auto concave=concave_prism(25.);
        const auto vertical=vertical_edges(concave,25.);
        const auto inside=std::ranges::find_if(vertical,[](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto point=curve.Value(curve.FirstParameter());
            return std::abs(point.X()-10.)<1.0e-9&&
                std::abs(point.Y()-10.)<1.0e-9;
        });
        require(inside!=vertical.end(),
            "Concave prism fixture lost its internal edge");
        verify_result(concave,{*inside},3.,.001);
        const auto outside=std::ranges::find_if(vertical,[](const auto& edge) {
            const BRepAdaptor_Curve curve(edge);
            const auto point=curve.Value(curve.FirstParameter());
            return std::abs(point.X())<1.0e-9&&
                std::abs(point.Y())<1.0e-9;
        });
        require(outside!=vertical.end(),
            "Concave prism fixture lost its external edge");
        const std::array orders{
            std::array{*outside,*inside},
            std::array{*inside,*outside}};
        for(const auto& order:orders) {
            const auto mixed=zima::kernel::occt_planar_edge_fillet(
                concave,order,2.,1.0e-7);
            require(mixed.history&&
                    BRepCheck_Analyzer(mixed.shape,true,true,false).IsValid()&&
                    mixed.fillet_faces.size()==order.size()&&
                    std::ranges::all_of(mixed.fillet_faces,
                        [](const auto& faces){return !faces.empty();}),
                "Mixed outer/inner Fillet lost its valid Body, faces or history");
            near(volume(mixed.shape),volume(concave),
                "Mixed outer/inner Fillet did not balance equal-radius CUT and FUSE");
            for(const auto& edge:order) {
                bool generated_face_found=false;
                for(const auto& descendant:mixed.Generated(edge))
                    if(descendant.ShapeType()==TopAbs_FACE&&
                       BRepAdaptor_Surface(TopoDS::Face(descendant),true).
                           GetType()==GeomAbs_Cylinder)
                        generated_face_found=true;
                require(generated_face_found,
                    "Mixed outer/inner Fillet lost edge-to-face ancestry");
            }
        }
        const auto pocket=blind_pocket();
        const auto inner_node=edges_at_point(pocket,{9,9,18});
        require(inner_node.size()==3,
            "Blind-pocket fixture lost its three-branch inner node");
        verify_node(pocket,std::vector<TopoDS_Edge>(
            inner_node.begin(),inner_node.begin()+2),2.,
            "Two-branch inner ZIMA Fillet node is invalid",true);
        verify_node(pocket,inner_node,2.,
            "Three-branch inner ZIMA Fillet node is invalid");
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
            "Through-notch ZIMA Fillet terminal is invalid");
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
            "Side-reaching pocket ZIMA Fillet terminal is invalid");
    }
    {
        std::cerr<<"fillet-test: circular paths\n";
        for(const double angle:{2.*std::numbers::pi,
                std::numbers::pi/2.}) {
            const auto cylinder=BRepPrimAPI_MakeCylinder(10,20,angle).Shape();
            TopoDS_Edge curved;
            for(TopExp_Explorer edge(cylinder,TopAbs_EDGE);
                    edge.More();edge.Next()) {
                const auto candidate=TopoDS::Edge(edge.Current());
                const BRepAdaptor_Curve curve(candidate);
                if(curve.GetType()==GeomAbs_Circle&&
                   std::abs(curve.Value(curve.FirstParameter()).Z()-20.)<
                        1.0e-9) {
                    curved=candidate;break;
                }
            }
            require(!curved.IsNull(),
                "Cylinder fixture lost its circular top rim");
            verify_circular_result(cylinder,curved,1.);
            if(angle<2.*std::numbers::pi-1.0e-9) {
                const auto ends=circular_end_faces(cylinder,curved);
                verify_circular_result(cylinder,curved,1.,ends);
                auto invalid=ends;
                invalid.first=ends.last;
                bool rejected=false;
                try {
                    const std::array edges{curved};
                    const std::array end_faces{invalid};
                    static_cast<void>(zima::kernel::occt_planar_edge_fillet(
                        cylinder,edges,1.,1.0e-7,end_faces));
                } catch(const std::invalid_argument&) {
                    rejected=true;
                }
                require(rejected,
                    "Circular ZIMA Fillet accepted an end face away from its route endpoint");
            }
        }
    }
    {
        std::cerr<<"fillet-test: rolling curved supports\n";
        constexpr double height=40.;
        const auto cylinder=BRepPrimAPI_MakeCylinder(100.,height).Shape();
        const auto half_box=BRepPrimAPI_MakeBox(gp_Pnt(-120.,-120.,0.),
            gp_Pnt(20.,120.,height)).Shape();
        const auto plane_circle=common_solid(cylinder,half_box,
            "Plane-circle rolling-support fixture failed");
        std::cerr<<"  plane-circle\n";
        verify_rolling_support(plane_circle,
            rolling_support_edge(plane_circle,height,GeomAbs_Plane,
                GeomAbs_Cylinder),5.,height,
            {GeomAbs_Plane,GeomAbs_Cylinder},
            "Plane-circle rolling-support Fillet lost a support contact");

        const auto first_circle=BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(-30.,0.,0.),gp_Dir(0.,0.,1.)),100.,height).
            Shape();
        const auto second_circle=BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(30.,0.,0.),gp_Dir(0.,0.,1.)),100.,height).
            Shape();
        const auto circle_circle=common_solid(first_circle,second_circle,
            "Circle-circle rolling-support fixture failed");
        std::cerr<<"  circle-circle\n";
        verify_rolling_support(circle_circle,
            rolling_support_edge(circle_circle,height,GeomAbs_Cylinder,
                GeomAbs_Cylinder),5.,height,
            {GeomAbs_Cylinder,GeomAbs_Cylinder},
            "Circle-circle rolling-support Fillet lost a support contact");

        const auto ellipse=ellipse_prism(120.,80.,height);
        const auto ellipse_circle_source=BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(30.,0.,0.),gp_Dir(0.,0.,1.)),90.,height).
            Shape();
        const auto ellipse_circle=common_solid(ellipse,
            ellipse_circle_source,
            "Ellipse-circle rolling-support fixture failed");
        std::cerr<<"  ellipse-circle\n";
        verify_rolling_support(ellipse_circle,
            rolling_support_edge(ellipse_circle,height,
                GeomAbs_SurfaceOfExtrusion,GeomAbs_Cylinder),3.,height,
            {GeomAbs_SurfaceOfExtrusion,GeomAbs_Cylinder},
            "Ellipse-circle rolling-support Fillet lost a support contact");

        const auto spline=spline_prism(height);
        const auto spline_circle_source=
            BRepPrimAPI_MakeCylinder(80.,height).Shape();
        const auto spline_circle=common_solid(spline,spline_circle_source,
            "Spline-circle rolling-support fixture failed");
        std::cerr<<"  spline-circle\n";
        verify_rolling_support(spline_circle,
            rolling_support_edge(spline_circle,height,
                GeomAbs_SurfaceOfExtrusion,GeomAbs_Cylinder),3.,height,
            {GeomAbs_SurfaceOfExtrusion,GeomAbs_Cylinder},
            "Spline-circle rolling-support Fillet lost a support contact");
    }
    {
        std::cerr<<"fillet-test: straight B-spline path\n";
        const auto fixture=straight_spline_fixture();
        verify_result(fixture.shape,{fixture.edge},1.5);
    }
    {
        std::cerr<<"fillet-test: connected curved B-spline route\n";
        const auto fixture=spline_route_fixture();
        const std::array route_sizes{fixture.route.size()};
        const auto verify=[&](const auto& route) {
            const auto result=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,route,4.,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,route_sizes);
            require(result.history&&result.metrics.cutter_solids==1&&
                    BRepCheck_Analyzer(result.Shape(),true,true,false).
                        IsValid()&&
                    result.fillet_faces.size()==fixture.route.size()&&
                    std::ranges::all_of(result.fillet_faces,
                        [](const auto& faces){return !faces.empty();}),
                "Connected curved B-spline Fillet route lost its valid Body, faces or history");
            return result;
        };
        const auto result=verify(fixture.route);
        auto reversed_route=fixture.route;
        std::ranges::reverse(reversed_route);
        const auto reversed=verify(reversed_route);
        near(volume(reversed.Shape()),volume(result.Shape()),
            "Connected curved B-spline Fillet volume depends on route orientation");
        near(area(reversed.Shape()),area(result.Shape()),
            "Connected curved B-spline Fillet area depends on route orientation");
    }
    {
        std::cerr<<"fillet-test: angled end\n";
        const auto fixture=angled_end_fixture();
        const std::array edges{fixture.edge};
        const std::array ends{fixture.ends};
        for(const double radius:{2.,12.}) {
            const auto explicit_end=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,edges,radius,1.0e-7,ends);
            require(BRepCheck_Analyzer(explicit_end.Shape(),true,true,false).
                        IsValid()&&
                    explicit_end.fillet_faces.size()==1&&
                    !explicit_end.fillet_faces.front().empty()&&
                    explicit_end.analytic_removal_domains.front().
                        axial_extension>0.,
                "Custom planar Fillet did not trim a valid angled end");
            const auto automatic=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,edges,radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope);
            require(BRepCheck_Analyzer(automatic.Shape(),true,true,false).
                        IsValid()&&
                    automatic.analytic_removal_domains.front().
                        axial_extension>0.,
                "Automatic ZIMA Fillet did not detect its angled end face");
            near(volume(automatic.Shape()),volume(explicit_end.Shape()),
                "Automatic ZIMA Fillet differs from the explicit angled end");
            near(area(automatic.Shape()),area(explicit_end.Shape()),
                "Automatic ZIMA Fillet area differs from the explicit angled end");
        }
    }
    {
        std::cerr<<"fillet-test: tangent Up To end\n";
        const auto fixture=tangent_end_fixture();
        const std::array route_sizes{std::size_t{2}};
        const std::array separate_route_sizes{
            std::size_t{1},std::size_t{1}};
        for(const double radius:{1.,3.}) {
            const auto result=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,fixture.route,radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,route_sizes);
            const auto separately_selected=
                zima::kernel::occt_planar_edge_fillet(
                    fixture.shape,fixture.route,radius,1.0e-7,{},
                    zima::kernel::OcctPlanarEdgeFilletEndMode::
                        AutomaticBodyEnvelope,separate_route_sizes);
            require(BRepCheck_Analyzer(result.Shape(),true,true,false).IsValid()&&
                    result.fillet_faces.size()==2&&
                    std::ranges::all_of(result.fillet_faces,
                        [](const auto& faces){return !faces.empty();}),
                "ZIMA Fillet did not automatically terminate a route on its tangent material face");
            require(separately_selected.metrics.cutter_solids==1&&
                    BRepCheck_Analyzer(separately_selected.Shape(),true,true,
                        false).IsValid(),
                "Separately selected tangent line and arc were trimmed as two route ends");
            near(volume(separately_selected.Shape()),volume(result.Shape()),
                "Separately selected tangent line and arc changed route volume");
            near(area(separately_selected.Shape()),area(result.Shape()),
                "Separately selected tangent line and arc changed route area");
        }
    }
    {
        std::cerr<<"fillet-test: preceding-radius tangent plane\n";
        const auto pocket=blind_pocket();
        const auto first_edge=straight_edge_between(pocket,
            {9,9,18},{9,21,18});
        require(!first_edge.IsNull(),
            "Preceding-radius terminal fixture lost its first route");
        const auto first=zima::kernel::occt_planar_edge_fillet(
            pocket,std::array{first_edge},3.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::Perpendicular);
        require(first.history&&
                BRepCheck_Analyzer(first.shape,true,true,false).IsValid(),
            "Preceding-radius terminal fixture could not make its first Fillet");
        const gp_Pnt arc_terminal(9,9,21);
        const gp_Pnt shared(12,9,18);
        const auto arc=circular_edge_between(first.shape,arc_terminal,
            shared,3.);
        const auto line=straight_edge_between(first.shape,shared,
            {21,9,18});
        require(!arc.IsNull(),
            "Preceding-radius terminal fixture lost its circular route member");
        require(!line.IsNull(),
            "Preceding-radius terminal fixture lost its straight route member");
        const std::array route{arc,line};
        const std::array route_sizes{route.size()};
        const auto result=zima::kernel::occt_planar_edge_fillet(
            first.shape,route,1.,1.0e-7,{},
            zima::kernel::OcctPlanarEdgeFilletEndMode::
                AutomaticBodyEnvelope,route_sizes);
        // Persisted route flags use the underlying curve parameter order,
        // even when an arc is reversed while assembling the oriented spine.
        for(const bool reverse_arc:{false,true}) {
            auto authored_route=route;
            if(reverse_arc)authored_route[0].Reverse();
            std::array<zima::kernel::OcctPlanarEdgeEndFaces,2> ends;
            for(std::size_t i=0;i<authored_route.size();++i) {
                TopoDS_Vertex a,b;TopExp::Vertices(authored_route[i],a,b,false);
                ends[i].automatic_first=BRep_Tool::Pnt(a).Distance(shared)>1.e-7;
                ends[i].automatic_last=BRep_Tool::Pnt(b).Distance(shared)>1.e-7;
            }
            const auto authored=zima::kernel::occt_planar_edge_fillet(first.shape,authored_route,
                1.,1.e-7,ends,zima::kernel::OcctPlanarEdgeFilletEndMode::AutomaticBodyEnvelope,route_sizes);
            near(volume(authored.Shape()),volume(result.Shape()),"Authored Cut selected the wrong end of a reversed arc");
            near(area(authored.Shape()),area(result.Shape()),"Authored Cut left an untrimmed arc section");
        }
        require(result.history&&result.metrics.cutter_solids==1&&
                BRepCheck_Analyzer(result.shape,true,true,false).IsValid()&&
                result.fillet_faces.size()==route.size()&&
                std::ranges::all_of(result.fillet_faces,
                    [](const auto& faces){return !faces.empty();}),
            "Second Fillet lost its preceding-radius arc-line route");
        const auto forbidden=BRepPrimAPI_MakeBox(
            gp_Pnt(0,8,18.0001),gp_Pnt(8.9999,10,23)).Shape();
        for(const auto& route_faces:result.fillet_faces)
            for(const auto& face:route_faces) {
                BRepAlgoAPI_Common crossed(face,forbidden);
                crossed.SetNonDestructive(true);
                crossed.Build();
                const double crossed_area=crossed.IsDone()
                    ?area(crossed.Shape()):1.0;
                require(crossed.IsDone()&&crossed_area<=1.0e-7,
                    "A route Fillet crossed its tangent terminal plane");
            }
        const auto beyond_terminal=BRepPrimAPI_MakeBox(
            gp_Pnt(7.5,7.5,21.0001),gp_Pnt(13.5,13.5,24.)).Shape();
        const auto changed_beyond_terminal=[&](const TopoDS_Shape& left,
                const TopoDS_Shape& right) {
            BRepAlgoAPI_Cut difference(left,right);
            difference.SetNonDestructive(true);
            difference.Build();
            require(difference.IsDone(),
                "Tangent terminal change comparison failed");
            BRepAlgoAPI_Common beyond(difference.Shape(),beyond_terminal);
            beyond.SetNonDestructive(true);
            beyond.Build();
            require(beyond.IsDone(),
                "Tangent terminal extension comparison failed");
            return volume(beyond.Shape());
        };
        require(changed_beyond_terminal(result.shape,first.shape)<=1.0e-7&&
                changed_beyond_terminal(first.shape,result.shape)<=1.0e-7,
            "A tangent route extension left a planar wedge beyond its endpoint");
    }
    {
        std::cerr<<"fillet-test: exact planar half turn\n";
        const auto fixture=half_turn_route_fixture();
        const std::array route_sizes{fixture.route.size()};
        for(const double radius:{1.,6.,12.}) {
            const auto result=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,fixture.route,radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,route_sizes);
            auto reversed_route=fixture.route;
            std::ranges::reverse(reversed_route);
            const auto reversed=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,reversed_route,radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,route_sizes);
            require(result.history&&reversed.history&&
                    BRepCheck_Analyzer(result.Shape(),true,true,false).
                        IsValid()&&
                    BRepCheck_Analyzer(reversed.Shape(),true,true,false).
                        IsValid()&&
                    result.fillet_faces.size()==fixture.route.size()&&
                    std::ranges::all_of(result.fillet_faces,
                        [](const auto& faces){return !faces.empty();}),
                "ZIMA Fillet lost its exact planar half-turn route");
            near(volume(reversed.Shape()),volume(result.Shape()),
                "Half-turn ZIMA Fillet volume depends on route orientation");
            near(area(reversed.Shape()),area(result.Shape()),
                "Half-turn ZIMA Fillet area depends on route orientation");
        }
    }
    {
        std::cerr<<"fillet-test: returning tangent terminal\n";
        const auto fixture=returning_terminal_route_fixture();
        const std::array route_sizes{fixture.route.size()};
        constexpr double radius=5.;
        const auto verify=[&](const auto& route) {
            const auto result=zima::kernel::occt_planar_edge_fillet(
                fixture.shape,route,radius,1.0e-7,{},
                zima::kernel::OcctPlanarEdgeFilletEndMode::
                    AutomaticBodyEnvelope,route_sizes);
            require(result.history&&result.metrics.cutter_solids==1&&
                    BRepCheck_Analyzer(result.Shape(),true,true,false).
                        IsValid()&&
                    result.fillet_faces.size()==fixture.route.size()&&
                    std::ranges::all_of(result.fillet_faces,
                        [](const auto& faces){return !faces.empty();}),
                "ZIMA Fillet lost its returning tangent-terminal route");
            const double expected=radius*(std::sqrt(2.)-1.);
            for(const auto& edge:fixture.route) {
                const BRepAdaptor_Curve curve(edge);
                const auto midpoint=curve.Value((curve.FirstParameter()+
                    curve.LastParameter())/2.);
                BRepExtrema_DistShapeShape distance(
                    BRepBuilderAPI_MakeVertex(midpoint).Vertex(),
                    result.Shape());
                distance.Perform();
                require(distance.IsDone()&&
                        std::abs(distance.Value()-expected)<1.0e-6,
                    "A returning route member remained unfilleted after terminal trimming");
            }
            return result;
        };
        const auto forward=verify(fixture.route);
        auto reversed_route=fixture.route;
        std::ranges::reverse(reversed_route);
        const auto reversed=verify(reversed_route);
        near(volume(reversed.Shape()),volume(forward.Shape()),
            "Returning-terminal ZIMA Fillet volume depends on route orientation");
        near(area(reversed.Shape()),area(forward.Shape()),
            "Returning-terminal ZIMA Fillet area depends on route orientation");
    }
    std::cout<<"Custom planar edge Fillet: convex/concave 90-degree, inner/outer two/three-branch and staggered-step nodes, through-notch and side-pocket terminals, mixed CUT/FUSE order, batch, 60-degree, perpendicular/angled/tangent Up To ends, exact plane/circle, circle/circle, ellipse/circle and spline/circle rolling supports, cylinder/sphere ancestry and rejection checks passed\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
