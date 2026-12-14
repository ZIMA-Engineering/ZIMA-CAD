#include "blender_net.hpp"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <BRep_Builder.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <STEPControl_Writer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Face.hxx>
#include <QFile>
#include <sstream>

namespace zima::interchange::blender {
namespace {
constexpr double tolerance = 1.e-7; // mm

void addObject(const Json& object, BRep_Builder& builder, TopoDS_Compound& scene) {
    BRepBuilderAPI_Sewing sewing(tolerance);
    const bool mesh = object.contains("vertices");
    if (mesh) {
        const auto& vertices = object.at("vertices");
        const auto& triangles = object.at("triangles");
        check(vertices.is_array() && vertices.size() <= 300000 && triangles.is_array() &&
                  !triangles.empty() && triangles.size() <= 100000, "mesh-size");
        std::vector<gp_Pnt> points;
        points.reserve(vertices.size());
        for (const auto& v : vertices) {
            check(v.is_array() && v.size() == 3, "vertex");
            for (const auto& c : v)
                check(c.is_number() && std::abs(c.get<double>()) < 1.e9, "coordinate");
            points.emplace_back(v.at(0).get<double>(), v.at(1).get<double>(), v.at(2).get<double>());
        }
        for (const auto& triangle : triangles) {
            check(triangle.is_array() && triangle.size() == 3, "triangle");
            BRepBuilderAPI_MakePolygon polygon;
            for (const auto& index : triangle) {
                check(index.is_number_unsigned(), "index");
                polygon.Add(points.at(index.get<size_t>()));
            }
            polygon.Close();
            check(polygon.IsDone(), "polygon");
            BRepBuilderAPI_MakeFace face(polygon.Wire(), true);
            check(face.IsDone(), "triangle-face");
            sewing.Add(face.Face());
        }
    } else {
        const auto& patches = object.at("patches");
        check(patches.is_array() && !patches.empty(), "patches");
        for (const auto& patch : patches) {
            BRepBuilderAPI_MakeFace face(surface(patch), tolerance);
            check(face.IsDone(), "surface-face");
            sewing.Add(face.Face());
        }
    }
    sewing.Perform();
    auto shape = sewing.SewedShape();
    check(!shape.IsNull() && sewing.NbDeletedFaces() == 0 && sewing.NbMultipleEdges() == 0, "sewing");
    if (mesh) {
        // Remove coplanar triangulation seams, keeping all actual creases.
        ShapeUpgrade_UnifySameDomain simplify(shape, true, true, false);
        simplify.SetLinearTolerance(tolerance);
        simplify.SetAngularTolerance(1.e-10);
        simplify.Build();
        shape = simplify.Shape();
    }
    check(!shape.IsNull() && BRepCheck_Analyzer(shape).IsValid(), "invalid-object");
    bool added = false;
    for (TopExp_Explorer it(shape, TopAbs_SHELL); it.More(); it.Next()) {
        auto shell = TopoDS::Shell(it.Current());
        if (shell.Closed()) {
            auto solid = BRepBuilderAPI_MakeSolid(shell).Solid();
            check(BRepLib::OrientClosedSolid(solid) && BRepCheck_Analyzer(solid).IsValid(), "invalid-solid");
            builder.Add(scene, solid);
        } else {
            builder.Add(scene, shell);
        }
        added = true;
    }
    for (TopExp_Explorer it(shape, TopAbs_FACE, TopAbs_SHELL); it.More(); it.Next()) {
        builder.Add(scene, it.Current());
        added = true;
    }
    check(added, "empty-object");
}
} // namespace

bool sceneToStep(const QString& source, const QString& destination) try {
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly) || input.size() > 64 * 1024 * 1024)
        return false;
    auto bytes = input.readAll();
    const auto scene = Json::parse(bytes.constData(), bytes.constData() + bytes.size());
    const auto& objects = scene.at("objects");
    check(scene.at("schema") == "zc-blender-scene/1" && objects.is_array() && !objects.empty(), "scene");
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    for (const auto& object : objects)
        addObject(object, builder, compound);
    std::ostringstream stream;
    STEPControl_Writer writer;
    check(writer.Transfer(compound, STEPControl_AsIs) == IFSelect_RetDone &&
              writer.WriteStream(stream) == IFSelect_RetDone && stream.good(), "step-write");
    QFile output(destination);
    const auto data = stream.view();
    return output.open(QIODevice::NewOnly | QIODevice::WriteOnly) &&
           output.write(data.data(), data.size()) == qint64(data.size()) && output.flush();
} catch (const Standard_Failure&) {
    return false;
} catch (const std::exception&) {
    return false;
}
} // namespace zima::interchange::blender
