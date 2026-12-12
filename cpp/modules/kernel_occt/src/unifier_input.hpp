#pragma once

#include <BRep_Builder.hxx>
#include <BRep_TFace.hxx>
#include <BRep_TEdge.hxx>
#include <BRep_PolygonOnTriangulation.hxx>
#include <BRep_PolygonOnClosedTriangulation.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <NCollection_DataMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_Shape.hxx>
#include <vector>
#include <unordered_map>

namespace zima::kernel::detail {

// UnifySameDomain's edge cleanup can modify shared edge representations even
// in safe-input mode. Give each attempt private topology, retaining every
// exact geometric representation (including p-curves for earlier supports).
// BRepBuilderAPI_Copy rebuilds those representations and can drop a second
// periodic p-curve. EmptyCopied preserves them without that reconstruction.
// It discards face triangulations, however. Clone those and their edge polygons
// together, so unchanged faces retain their mesh without sharing mutable data.
class UnifierInput {
    NCollection_DataMap<TopoDS_Shape,TopoDS_Shape,TopTools_ShapeMapHasher> copies_;
    BRep_Builder builder_;
    std::unordered_map<const Poly_Triangulation*,Handle(Poly_Triangulation)> meshes_;
    TopoDS_Shape shape_;

    Handle(Poly_Triangulation) mesh_copy(const Handle(Poly_Triangulation)& source) {
        if(source.IsNull())return {};
        auto [found,inserted]=meshes_.try_emplace(source.get());
        if(inserted)found->second=source->Copy();
        return found->second;
    }
    void copy_mesh(const TopoDS_Shape& source,const TopoDS_Shape& target) {
        if(source.ShapeType()==TopAbs_FACE) {
            const auto original=occ::down_cast<BRep_TFace>(source.TShape());
            const auto copied=occ::down_cast<BRep_TFace>(target.TShape());
            NCollection_List<Handle(Poly_Triangulation)> meshes;
            for(const auto& mesh:original->Triangulations())meshes.Append(mesh_copy(mesh));
            copied->Triangulations(meshes,mesh_copy(original->ActiveTriangulation()));
        } else if(source.ShapeType()==TopAbs_EDGE) {
            const auto original=occ::down_cast<BRep_TEdge>(source.TShape());
            const auto copied=occ::down_cast<BRep_TEdge>(target.TShape());
            copied->ChangeCurves().Clear();
            for(const auto& curve:original->Curves()) {
                if(curve->IsPolygonOnClosedTriangulation())
                    copied->ChangeCurves().Append(new BRep_PolygonOnClosedTriangulation(
                        curve->PolygonOnTriangulation()->Copy(),curve->PolygonOnTriangulation2()->Copy(),
                        mesh_copy(curve->Triangulation()),curve->Location()));
                else if(curve->IsPolygonOnTriangulation())
                    copied->ChangeCurves().Append(new BRep_PolygonOnTriangulation(
                        curve->PolygonOnTriangulation()->Copy(),mesh_copy(curve->Triangulation()),curve->Location()));
                else copied->ChangeCurves().Append(curve->Copy());
            }
        }
    }

    static TopoDS_Shape key(const TopoDS_Shape& shape) {
        return shape.Located(TopLoc_Location{}).Oriented(TopAbs_FORWARD);
    }
    TopoDS_Shape copy(const TopoDS_Shape& source) {
        if(source.IsNull())return source;
        const auto local=key(source);
        if(!copies_.IsBound(local)) {
            auto result=local.EmptyCopied();
            copy_mesh(local,result);
            for(TopoDS_Iterator child(local,false,false);child.More();child.Next())
                builder_.Add(result,copy(child.Value()));
            result.Closed(local.Closed());
            copies_.Bind(local,result);
        }
        return copies_.Find(local).Located(source.Location()).Oriented(source.Orientation());
    }
public:
    explicit UnifierInput(const TopoDS_Shape& source):shape_(copy(source)) {}
    const TopoDS_Shape& shape() const { return shape_; }
    TopoDS_Shape mapped(const TopoDS_Shape& source) const {
        if(source.IsNull())return source;
        const auto* found=copies_.Seek(key(source));
        return found?found->Located(source.Location()).Oriented(source.Orientation()):source;
    }
    template<class Owned> std::vector<Owned> bindings(const std::vector<Owned>& source) const {
        auto result=source;
        for(auto& item:result)item.shape=mapped(item.shape);
        return result;
    }
    std::vector<TopoDS_Shape> edges(const std::vector<TopoDS_Shape>& source) const {
        auto result=source;
        for(auto& edge:result)edge=mapped(edge);
        return result;
    }
};

} // namespace zima::kernel::detail
