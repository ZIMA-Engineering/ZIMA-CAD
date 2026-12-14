#include <zima/kernel/figure_mesh.hpp>
#include <BRepTools_ShapeSet.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace zima::kernel::figure {
namespace {
constexpr std::size_t maxIndices = 6'000'000;
void require(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid or unsupported GLB model.");
}
}

std::shared_ptr<const std::string> freeze(std::span<const Vec3> vertices,
        std::span<const std::uint32_t> indices, std::span<const std::size_t> counts) {
    require(!indices.empty() && indices.size() <= maxIndices);
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    // Keep indexed triangles. Reuse shared vertices within a material and
    // reset only touched indices between material ranges.
    std::vector<int> local(vertices.size());
    std::vector<std::uint32_t> used;
    std::size_t start = 0;
    for (auto count : counts) {
        require(count && count % 3 == 0 && count <= indices.size() - start);
        const auto group = indices.subspan(start, count);
        used.clear();
        for (auto index : group) {
            require(index < vertices.size());
            if (!local[index]) {
                used.push_back(index);
                local[index] = static_cast<int>(used.size());
            }
        }
        Handle(Poly_Triangulation) mesh = new Poly_Triangulation(
            static_cast<int>(used.size()), static_cast<int>(count/3), false);
        for (auto index : used) {
            const auto& p = vertices[index];
            require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
            mesh->SetNode(local[index], gp_Pnt(p.x,p.y,p.z));
        }
        for (std::size_t k=0; k<count; k+=3)
            mesh->SetTriangle(static_cast<int>(k/3+1), Poly_Triangle(
                local[group[k]], local[group[k+1]], local[group[k+2]]));
        for (auto index : used) local[index]=0;
        TopoDS_Face face;
        builder.MakeFace(face,mesh);
        builder.Add(compound,face);
        start+=count;
    }
    require(start == indices.size());
    BRepTools_ShapeSet archive(true,false);
    archive.SetFormatNb(TopTools_FormatVersion_CURRENT);
    archive.Add(compound);
    std::ostringstream stream;
    archive.Write(stream);
    archive.Write(compound,stream);
    require(stream.good());
    return std::make_shared<const std::string>(std::move(stream).str());
}

ViewerMesh display(const StepRequest& step, const std::string& owner, const gp_Trsf& placement) {
    require(step.frozen_brep && !step.frozen_brep->empty());
    std::istringstream input(*step.frozen_brep);
    BRep_Builder builder;
    BRepTools_ShapeSet archive(builder);
    archive.Read(input);
    TopoDS_Shape shape;
    archive.Read(shape,input);
    require(!shape.IsNull() && shape.ShapeType()==TopAbs_COMPOUND);
    ViewerMesh result;
    std::size_t group=0;
    for (TopoDS_Iterator it(shape); it.More(); it.Next()) {
        require(it.Value().ShapeType()==TopAbs_FACE);
        const auto& face=TopoDS::Face(it.Value());
        TopLoc_Location location;
        const auto& mesh=BRep_Tool::Triangulation(face,location);
        require(!mesh.IsNull() && mesh->NbNodes()>0 && mesh->NbTriangles()>0 &&
            result.vertices.size()+mesh->NbNodes()<=maxIndices &&
            result.triangles.size()+3ull*mesh->NbTriangles()<=maxIndices);
        const auto offset=static_cast<std::uint32_t>(result.vertices.size());
        const auto transform=placement*location.Transformation();
        for (int i=1;i<=mesh->NbNodes();++i) {
            const auto p=mesh->Node(i).Transformed(transform);
            require(std::isfinite(p.X()) && std::isfinite(p.Y()) && std::isfinite(p.Z()));
            result.vertices.push_back({p.X(),p.Y(),p.Z()});
        }
        for (int i=1;i<=mesh->NbTriangles();++i) {
            const auto triangle=mesh->Triangle(i);
            for (int k=1;k<=3;++k) {
                const int node=triangle.Value(k);
                require(node>=1 && node<=mesh->NbNodes());
                result.triangles.push_back(offset+node-1);
            }
        }
        // Tags are for appearance and Body visibility only. Publish no
        // original reference geometry, measured faces or selectable wires.
        result.triangle_references.append_repeated(mesh->NbTriangles(),
            FaceReference{owner,std::string(materialPrefix)+std::to_string(group++),{}});
    }
    require(!result.triangles.empty());
    return result;
}
}
