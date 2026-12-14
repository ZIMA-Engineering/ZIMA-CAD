#include "solid.hpp"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ElCLib.hxx>
#include <ElSLib.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Circle.hxx>
#include <Geom_Plane.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>

#include <cmath>
#include <map>
#include <numbers>
#include <numeric>

namespace zima::proe_neutral {
namespace {
constexpr double tol = 1e-7; // mm
constexpr double angular = 1e-9;
constexpr double tau = 2 * std::numbers::pi;

gp_Pnt point(Point p) { return {p[0], p[1], p[2]}; }
gp_Vec unit(Point v)
{
    gp_Vec a(v[0], v[1], v[2]);
    if (std::abs(a.Magnitude() - 1) > angular) throw Error("non-unit-axis");
    return a;
}

gp_Ax2 axes(Point origin, Point x, Point y)
{
    const auto u = unit(x), v = unit(y);
    if (std::abs(u.Dot(v)) > angular) throw Error("oblique-frame");
    return {point(origin), u.Crossed(v), u};
}

gp_Circ circle(const Edge& edge)
{
    if (edge.radius <= tol || edge.end - edge.start <= angular ||
        edge.end - edge.start >= tau - angular || std::abs(edge.start) > tau * 2)
        throw Error("unsupported-arc");
    return {axes(edge.origin, edge.a, edge.b), edge.radius};
}

// Weld only endpoints joined by a source loop. Close coordinates alone do not
// imply a common vertex. No edge or face is rebuilt from display samples.
struct Topology {
    const Part& part;
    std::map<int, std::size_t> index;
    std::vector<std::size_t> parent;
    std::vector<gp_Pnt> points;
    std::vector<TopoDS_Edge> edges;
    std::vector<TopoDS_Vertex> vertices;

    std::size_t root(std::size_t i)
    {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    }

    std::size_t start(int id, int face) const
    {
        const auto it = index.find(id);
        if (it == index.end()) throw Error("unknown-edge");
        const auto& e = part.edges[it->second];
        int side = e.surfaces[0] == face ? 0 : 1;
        if (e.surfaces[side] != face) throw Error("edge-incidence");
        return it->second * 2 + (e.directions[side] == -1);
    }

    explicit Topology(const Part& p) : part(p), parent(2 * p.edges.size())
    {
        std::iota(parent.begin(), parent.end(), 0);
        std::vector<bool> used(parent.size());
        for (const auto& e : p.edges) {
            if (!index.emplace(e.id, index.size()).second) throw Error("duplicate-edge");
            if (e.surfaces[0] == -1 || e.surfaces[1] == -1) throw Error("open-boundary");
            if (e.surfaces[0] == e.surfaces[1] ||
                (e.directions != std::array{1, -1} && e.directions != std::array{-1, 1}))
                throw Error("unsupported-edge-sides");
            if (e.kind == "line") {
                points.push_back(point(e.a));
                points.push_back(point(e.b));
            } else if (e.kind == "arc") {
                const auto c = circle(e);
                points.push_back(ElCLib::Value(e.start, c));
                points.push_back(ElCLib::Value(e.end, c));
            } else {
                throw Error("unsupported-curve");
            }
        }
        for (const auto& f : p.surfaces) {
            if (f.loops.empty() || (f.orientation != 1 && f.orientation != -1))
                throw Error("invalid-face");
            for (const auto& loop : f.loops) {
                if (loop.size() < 2) throw Error("unsupported-loop");
                auto previous = start(loop.back(), f.id) ^ 1;
                for (auto id : loop) {
                    auto next = start(id, f.id);
                    if (used[next]) throw Error("repeated-side");
                    used[next] = true;
                    if (!points[next].IsEqual(points[previous], tol)) throw Error("disconnected-loop");
                    parent[root(next)] = root(previous);
                    previous = next ^ 1;
                }
            }
        }
        vertices.resize(points.size());
        for (std::size_t i = 0; i < points.size(); ++i) {
            if (!used[i]) throw Error("open-boundary");
            auto j = root(i);
            if (!points[i].IsEqual(points[j], tol)) throw Error("vertex-mismatch");
            if (vertices[j].IsNull()) vertices[j] = BRepBuilderAPI_MakeVertex(points[j]).Vertex();
        }
        for (const auto& e : p.edges) {
            const auto i = edges.size() * 2;
            const auto& a = vertices[root(i)];
            const auto& b = vertices[root(i + 1)];
            if (a.IsSame(b) || points[i].IsEqual(points[i + 1], tol)) throw Error("degenerate-edge");
            BRepBuilderAPI_MakeEdge maker = e.kind == "line" ? BRepBuilderAPI_MakeEdge(a, b)
                : BRepBuilderAPI_MakeEdge(new Geom_Circle(circle(e)), a, b, e.start, e.end);
            if (!maker.IsDone()) throw Error("edge-build");
            edges.push_back(maker.Edge());
        }
    }
};

// For the supported trims a cylinder pcurve is a straight line in (angle,
// axial distance). Prove the curve family and match the exact 3D parameter.
// No fitting from the file's auxiliary UV samples.
void cylinderCurve(const Surface& f, const gp_Cylinder& c, const Edge& e,
                   const TopoDS_Edge& edge, const TopoDS_Face& face)
{
    if (f.hi[0] - f.lo[0] >= tau - angular || std::abs(f.lo[0]) > tau * 2)
        throw Error("unsupported-seam");
    const gp_Vec axis(c.Axis().Direction());
    double first, last;
    auto curve = BRep_Tool::Curve(edge, first, last);
    double u, v;
    ElSLib::Parameters(c, curve->Value(first), u, v);
    const double center = std::midpoint(f.lo[0], f.hi[0]);
    u = center + std::remainder(u - center, tau);
    double du = 0, dv = 0;
    if (e.kind == "line") {
        const auto d = gp_Vec(point(e.a), point(e.b)).Normalized();
        if (d.Crossed(axis).Magnitude() > angular) throw Error("non-axial-line");
        dv = std::copysign(1., d.Dot(axis));
    } else {
        const gp_Vec normal(circle(e).Axis().Direction());
        if (std::abs(e.radius - f.radius) > tol || normal.Crossed(axis).Magnitude() > angular ||
            gp_Vec(c.Location(), point(e.origin)).Crossed(axis).Magnitude() > tol)
            throw Error("off-axis-arc");
        du = std::copysign(1., normal.Dot(axis));
    }
    for (double t : {first, std::midpoint(first, last), last}) {
        const double a = u + (t - first) * du;
        const double b = v + (t - first) * dv;
        if (a < f.lo[0] - angular || a > f.hi[0] + angular ||
            b < f.lo[1] - tol || b > f.hi[1] + tol ||
            !ElSLib::Value(a, b, c).IsEqual(curve->Value(t), tol))
            throw Error("cylinder-trim");
    }
    gp_Pnt2d origin(u - first * du, v - first * dv);
    BRep_Builder builder;
    builder.UpdateEdge(edge, new Geom2d_Line(origin, gp_Dir2d(du, dv)), face, tol);
    builder.Range(edge, face, first, last);
}

TopoDS_Face buildFace(const Topology& topology, const Surface& f)
{
    if (f.kind != "plane" && f.kind != "cylinder") throw Error("unsupported-surface");
    auto frame = axes(f.origin, f.x, f.y);
    if ((gp_Vec(frame.Direction()) - unit(f.z)).Magnitude() > angular)
        throw Error("invalid-handedness");
    if (f.lo[0] >= f.hi[0] || f.lo[1] >= f.hi[1]) throw Error("empty-domain");

    BRep_Builder builder;
    TopoDS_Face face;
    std::optional<gp_Cylinder> cylinder;
    if (f.kind == "plane") {
        builder.MakeFace(face, new Geom_Plane(gp_Pln(gp_Ax3(frame))), tol);
    } else if (f.radius > tol) {
        cylinder.emplace(gp_Ax3(frame), f.radius);
        builder.MakeFace(face, new Geom_CylindricalSurface(*cylinder), tol);
    } else {
        throw Error("invalid-radius");
    }
    for (const auto& loop : f.loops) {
        TopoDS_Wire wire;
        builder.MakeWire(wire);
        for (auto id : loop) {
            const auto start = topology.start(id, f.id);
            const auto& e = topology.part.edges[start / 2];
            auto edge = topology.edges[start / 2];
            if (cylinder) {
                cylinderCurve(f, *cylinder, e, edge, face);
            } else {
                const gp_Pln plane{gp_Ax3(frame)};
                if (plane.Distance(topology.points[start]) > tol ||
                    plane.Distance(topology.points[start ^ 1]) > tol ||
                    (e.kind == "arc" && (plane.Distance(point(e.origin)) > tol ||
                        gp_Vec(circle(e).Axis().Direction()).Crossed(unit(f.z)).Magnitude() > angular)))
                    throw Error("off-plane-edge");
            }
            // In this dialect the face lies on the right of a directed use.
            // Normalize to the forward support before applying the face sense.
            if ((start % 2 == 0) == (f.orientation > 0)) edge.Reverse();
            builder.Add(wire, edge);
        }
        wire.Closed(true);
        builder.Add(face, wire);
    }
    if (f.orientation < 0) face.Reverse();
    return face;
}
} // namespace

TopoDS_Solid buildSolid(const Part& part, References* references)
{
    if (!part.unrecognized.empty()) throw Error("unrecognized-field", part.unrecognized[0].line);
    if (!part.quilts.empty()) throw Error("unsupported-quilt");
    if (part.lengthUnit != "MM" || std::abs(25.4 * part.inchesPerUnit - 1.) > 1e-12)
        throw Error("unsupported-unit");
    if (part.surfaces.empty() || part.edges.empty()) throw Error("missing-body");
    Topology topology(part);
    References bindings;
    BRep_Builder builder;
    TopoDS_Shell shell;
    builder.MakeShell(shell);
    for (const auto& surface : part.surfaces) {
        auto face = buildFace(topology, surface);
        builder.Add(shell, face);
        if (references) bindings.emplace("neu:face:" + std::to_string(surface.id), face);
    }
    if (references) {
        // A vertex belongs to the directed endpoints meeting there. Choose the
        // least source edge and end, independently of record and kernel order.
        std::map<std::size_t, std::pair<int, int>> endpoints;
        for (const auto& [id, index] : topology.index) {
            bindings.emplace("neu:edge:" + std::to_string(id), topology.edges[index]);
            for (int end : {0, 1}) endpoints.try_emplace(topology.root(2 * index + end), id, end);
        }
        for (const auto& [index, endpoint] : endpoints)
            bindings.emplace("neu:vertex:" + std::to_string(endpoint.first) +
                (endpoint.second ? ":end" : ":start"), topology.vertices[index]);
    }
    if (!BRep_Tool::IsClosed(shell)) throw Error("open-shell");
    shell.Closed(true);
    TopoDS_Solid solid;
    builder.MakeSolid(solid);
    builder.Add(solid, shell);
    if (!BRepCheck_Analyzer(solid, true, false, true).IsValid()) throw Error("invalid-solid");
    BRepClass3d_SolidClassifier outside(solid);
    outside.PerformInfinitePoint(tol);
    if (outside.State() != TopAbs_OUT) throw Error("unbounded-solid");
    if (references) *references = std::move(bindings);
    return solid;
}

} // namespace zima::proe_neutral
