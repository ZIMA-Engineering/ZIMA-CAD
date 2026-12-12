#include "../modules/kernel_occt/src/unifier_input.hpp"
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Curve.hxx>
#include <TopExp_Explorer.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>

static void verify_unifier_inputs() {
    const auto volume=[](const TopoDS_Shape& shape) {
        GProp_GProps result;BRepGProp::VolumeProperties(shape,result);return result.Mass();
    };
    const auto serialized=[](const TopoDS_Shape& shape) {
        std::ostringstream stream;BRepTools::Write(shape,stream);return stream.str();
    };
    for(bool meshed:{false,true})for(bool reverse:{false,true})for(bool located:{false,true}) {
        auto first=BRepPrimAPI_MakeCylinder(20.,40.).Shape();
        gp_Ax2 axis(gp_Pnt(0,0,reverse?65.:25.),gp_Dir(0,0,reverse?-1.:1.));
        auto second=BRepPrimAPI_MakeCylinder(axis,20.,40.).Shape();
        BRepAlgoAPI_Fuse joined(first,second);
        require(joined.IsDone(),"Cannot prepare adjacent periodic unifier input");
        auto source=joined.Shape();
        if(located) {
            gp_Trsf transform;transform.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(1,2,3)),.7);
            transform.SetTranslationPart(gp_Vec(17,-29,41));
            source.Location(TopLoc_Location(transform));
        }
        require(BRepCheck_Analyzer(source).IsValid(),"Invalid unifier source fixture");
        if(meshed)BRepMesh_IncrementalMesh mesher(source,.1,false,.5,true);
        const auto before=serialized(source);const auto expected_volume=volume(source);
        kernel::detail::UnifierInput input(source);
        require(BRepCheck_Analyzer(input.shape()).IsValid(),"Private unifier topology is invalid");
        require(std::abs(volume(input.shape())-expected_volume)<1e-7,"Private unifier topology changed material");
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> members,copied;
        TopExp::MapShapes(source,members);TopExp::MapShapes(input.shape(),copied);
        require(members.Extent()==copied.Extent(),"Private unifier topology lost shared shapes");
        for(const auto& item:members) {
            const auto mapped=input.mapped(item);
            require(copied.Contains(mapped)&&!mapped.IsPartner(item)&&mapped.Orientation()==item.Orientation()&&
                mapped.Location()==item.Location(),"Unifier mapping changed orientation, location or ownership");
            require(input.mapped(item.Reversed()).IsSame(mapped)&&
                input.mapped(item.Reversed()).Orientation()==item.Reversed().Orientation(),"Unifier mapping lost a reversed shared occurrence");
            if(item.ShapeType()==TopAbs_EDGE) {
                const auto original=occ::down_cast<BRep_TEdge>(item.TShape());
                const auto isolated=occ::down_cast<BRep_TEdge>(mapped.TShape());
                const auto exact_curves=[](const auto& curves) {
                    std::size_t count{};
                    for(const auto& curve:curves)if(curve->IsCurve3D()||curve->IsCurveOnSurface())++count;
                    return count;
                };
                require(exact_curves(original->Curves())==exact_curves(isolated->Curves())&&
                    original->Curves().Size()==isolated->Curves().Size()&&
                    original->SameParameter()==isolated->SameParameter()&&
                    original->SameRange()==isolated->SameRange()&&
                    original->Tolerance()==isolated->Tolerance(),"Unifier copy changed exact curve representations or tolerances");
            }
            if(item.ShapeType()==TopAbs_FACE) {
                const auto face=TopoDS::Face(item),private_face=TopoDS::Face(mapped);
                if(meshed) {
                    TopLoc_Location a,b;
                    const auto original=BRep_Tool::Triangulation(face,a),copied_mesh=BRep_Tool::Triangulation(private_face,b);
                    require(!original.IsNull()&&!copied_mesh.IsNull()&&original!=copied_mesh&&a==b&&
                        original->NbNodes()==copied_mesh->NbNodes()&&original->NbTriangles()==copied_mesh->NbTriangles(),
                        "Unifier mesh must be an independent exact copy");
                    for(int node=1;node<=original->NbNodes();++node)
                        require(original->Node(node).IsEqual(copied_mesh->Node(node),0.)&&
                            original->UVNode(node).IsEqual(copied_mesh->UVNode(node),0.),"Unifier mesh copy changed coordinates");
                    require(original->Deflection()==copied_mesh->Deflection(),"Unifier mesh copy changed accuracy");
                    for(int triangle=1;triangle<=original->NbTriangles();++triangle)for(int corner=1;corner<=3;++corner)
                        require(original->Triangle(triangle).Value(corner)==copied_mesh->Triangle(triangle).Value(corner),
                            "Unifier mesh copy changed triangle winding or connectivity");
                    for(TopExp_Explorer edge(face,TopAbs_EDGE);edge.More();edge.Next()) {
                        const auto polygon=BRep_Tool::PolygonOnTriangulation(TopoDS::Edge(edge.Current()),original,a);
                        const auto clone=BRep_Tool::PolygonOnTriangulation(TopoDS::Edge(input.mapped(edge.Current())),copied_mesh,b);
                        require(polygon.IsNull()==clone.IsNull(),"Unifier mesh lost an edge polygon binding");
                        if(!polygon.IsNull())require(polygon!=clone&&polygon->NbNodes()==clone->NbNodes(),
                            "Unifier mesh shares mutable edge polygon data");
                    }
                }
                for(TopExp_Explorer edges(face,TopAbs_EDGE);edges.More();edges.Next()) {
                    const auto edge=TopoDS::Edge(edges.Current());
                    double first{},last{},copy_first{},copy_last{};
                    auto curve=BRep_Tool::CurveOnSurface(edge,face,first,last);
                    auto clone=BRep_Tool::CurveOnSurface(TopoDS::Edge(input.mapped(edge)),private_face,copy_first,copy_last);
                    require(!curve.IsNull()&&!clone.IsNull()&&first==copy_first&&last==copy_last,"Unifier copy lost a periodic trim or its exact range");
                    for(double fraction:{0.,.25,.5,.75,1.})
                        require(curve->Value(first+(last-first)*fraction).Distance(clone->Value(first+(last-first)*fraction))<1e-12,
                            "Unifier copy changed an authored surface trim");
                }
            }
        }
        ShapeUpgrade_UnifySameDomain unify(input.shape(),true,true,false);
        unify.SetLinearTolerance(.001);unify.SetAngularTolerance(1e-9);unify.Build();
        require(!unify.Shape().IsNull()&&BRepCheck_Analyzer(unify.Shape()).IsValid(),"Private unification produced invalid material");
        require(std::abs(volume(unify.Shape())-expected_volume)<1e-7,"Private unification changed material volume");
        BRepMesh_IncrementalMesh refined(unify.Shape(),.05,false,.25,true);
        require(BRepCheck_Analyzer(source).IsValid()&&serialized(source)==before,"Unification changed a retained history input");
        // A second cleanup must also start from the untouched source, not a
        // discarded candidate's possibly changed edge representations.
        kernel::detail::UnifierInput retry(source);
        require(BRepCheck_Analyzer(retry.shape()).IsValid()&&std::abs(volume(retry.shape())-expected_volume)<1e-7,
            "A repeated unifier attempt inherited altered topology");
    }
    std::cout<<"Unifier inputs: exact periodic trims, reversed supports, locations, sharing, volume and source immutability passed\n";
}
