// Experimental Blender authoring bridge. The input is a single control net,
// never a tessellation. Keep this tool independent of the desktop runtime.
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRep_Tool.hxx>
#include <BRepLib.hxx>
#include <TopoDS_Solid.hxx>
#include <GProp_GProps.hxx>
#include <Geom_BSplineSurface.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <QCoreApplication>
#include <QFile>
#include <nlohmann/json.hpp>
#include <cmath>
#include <iostream>
#include <sstream>

namespace {
using Json = nlohmann::json;

void check(bool valid, const char* code) {
    if (!valid)
        throw std::invalid_argument(code);
}

struct Axis {
    int count, degree;
    bool endpoint;
    int size() const { return endpoint ? count - degree + 1 : count + degree + 1; }
    void knots(NCollection_Array1<double>& t, NCollection_Array1<int>& m) const {
        for (int i = 1; i <= size(); ++i) {
            t(i) = double(i - 1 - (endpoint ? 0 : degree)) / (count - degree);
            m(i) = endpoint && (i == 1 || i == size()) ? degree + 1 : 1;
        }
    }
};

Axis direction(const Json& values) {
    check(values.is_array() && values.size() == 3 && values.at(0).is_number_integer() &&
              values.at(1).is_number_integer() && values.at(2).is_boolean(),
          "axis");
    check(values.at(0) >= 2 && values.at(0) <= 256 && values.at(1) >= 2 && values.at(1) <= 6 &&
              values.at(1) <= values.at(0),
          "order");
    return {values.at(0).get<int>(), values.at(1).get<int>() - 1, values.at(2).get<bool>()};
}

occ::handle<Geom_BSplineSurface> surface(const Json& input) {
    check(input.at("schema") == "zc-blender-net/1", "schema");
    auto u = direction(input.at("u")), v = direction(input.at("v"));
    const auto& net = input.at("xyzw_mm");
    check(net.is_array() && int(net.size()) == u.count * v.count, "pole-count");
    NCollection_Array2<gp_Pnt> points(1, u.count, 1, v.count);
    NCollection_Array2<double> weights(1, u.count, 1, v.count);
    for (int i = 0; i < u.count * v.count; ++i) {
        const auto& p = net.at(i);
        check(p.is_array() && p.size() == 4, "pole");
        for (const auto& item : p)
            check(item.is_number() && std::abs(item.get<double>()) < 1.e9, "coordinate");
        const auto w = p.at(3).get<double>();
        check(w > 1.e-10, "weight");
        points(i % u.count + 1, i / u.count + 1) =
            gp_Pnt(p.at(0).get<double>(), p.at(1).get<double>(), p.at(2).get<double>());
        weights(i % u.count + 1, i / u.count + 1) = w;
    }
    NCollection_Array1<double> tu(1, u.size()), tv(1, v.size());
    NCollection_Array1<int> mu(1, u.size()), mv(1, v.size());
    u.knots(tu, mu);
    v.knots(tv, mv);
    occ::handle<Geom_BSplineSurface> patch =
        new Geom_BSplineSurface(points, weights, tu, tv, mu, mv, u.degree, v.degree);
    if (!u.endpoint || !v.endpoint)
        patch->Segment(0., 1., 0., 1.);
    return patch;
}

double measure(const TopoDS_Shape& shape, bool solid) {
    check(!shape.IsNull() && BRepCheck_Analyzer(shape).IsValid(), "invalid-shape");
    TopExp_Explorer ex(shape, solid ? TopAbs_SOLID : TopAbs_FACE);
    check(ex.More(), "missing-shape");
    auto body = ex.Current();
    ex.Next();
    check(!ex.More(), "multiple-shapes");
    GProp_GProps props;
    if (solid)
        BRepGProp::VolumeProperties(body, props, 1.e-9, true);
    else
        BRepGProp::SurfaceProperties(body, props, 1.e-9);
    check(std::isfinite(props.Mass()) && props.Mass() > 0, "measure");
    return props.Mass();
}

void convert(const Json& net, const QString& path, double thickness) {
    check(path.endsWith(".step", Qt::CaseInsensitive) || path.endsWith(".stp", Qt::CaseInsensitive),
          "extension");
    check(!QFile::exists(path), "exists");
    check(std::isfinite(thickness) && std::abs(thickness) < 1.e6 &&
              (thickness == 0 || std::abs(thickness) > 1.e-6),
          "thickness-mm");
    const auto spline = surface(net);
    BRepBuilderAPI_MakeFace face(spline, 1.e-7);
    check(face.IsDone(), "face");
    TopoDS_Shape shape = face.Face();
    const double area = measure(shape, false);
    const bool solid = thickness != 0.;
    if (solid) {
        BRepOffsetAPI_MakeThickSolid builder;
        builder.MakeThickSolidBySimple(shape, thickness);
        check(builder.IsDone(), "offset");
        check(!builder.Shape().IsNull() && builder.Shape().ShapeType() == TopAbs_SOLID, "offset-solid");
        // Positive normal offsets can return an inward-oriented shell.
        // Reorient the closed boundary without changing the chosen side.
        auto body = TopoDS::Solid(builder.Shape());
        check(BRepLib::OrientClosedSolid(body), "offset-orientation");
        shape = body;
    }
    const double before = solid ? measure(shape, true) : area;
    std::stringstream stream;
    STEPControl_Writer writer;
    check(writer.Transfer(shape, STEPControl_AsIs) == IFSelect_RetDone &&
              writer.WriteStream(stream) == IFSelect_RetDone && stream.good(),
          "step-write");
    STEPControl_Reader reader;
    check(reader.ReadStream("panel.step", stream) == IFSelect_RetDone && reader.TransferRoots() == 1,
          "step-read");
    auto back = reader.OneShape();
    const double after = measure(back, solid);
    check(std::abs(before - after) <= std::max(1.e-6, 1.e-7 * before), "step-measure");
    // Require one reloaded face on the original locus. The parameter range
    // of an exchanged surface may differ from that of the source net.
    bool found = false;
    for (TopExp_Explorer f(back, TopAbs_FACE); f.More() && !found; f.Next()) {
        auto support = BRep_Tool::Surface(TopoDS::Face(f.Current()));
        if (support.IsNull())
            continue;
        found = true;
        for (double u : {.13, .5, .87})
            for (double v : {.18, .5, .82}) {
                if (!found)
                    break;
                GeomAPI_ProjectPointOnSurf projection(spline->Value(u, v), support);
                found = projection.NbPoints() > 0 && projection.LowerDistance() < 1.e-5;
            }
    }
    check(found, "step-surface");
    if (solid) {
        gp_Pnt p;
        gp_Vec du, dv;
        spline->D1(.5, .5, p, du, dv);
        auto n = du.Crossed(dv);
        check(n.Magnitude() > 1.e-12, "singular-center");
        const auto target = p.Translated(n.Normalized() * thickness);
        bool correctSide = false;
        for (TopExp_Explorer f(back, TopAbs_FACE); f.More() && !correctSide; f.Next()) {
            auto support = BRep_Tool::Surface(TopoDS::Face(f.Current()));
            if (support.IsNull())
                continue;
            GeomAPI_ProjectPointOnSurf projection(target, support);
            correctSide = projection.NbPoints() > 0 && projection.LowerDistance() < 1.e-5;
        }
        check(correctSide, "step-offset");
    }
    const auto output = stream.str();
    QFile destination(path);
    check(destination.open(QIODevice::WriteOnly | QIODevice::NewOnly), "open-output");
    if (destination.write(output.data(), output.size()) != qint64(output.size()) || !destination.flush()) {
        destination.remove();
        throw std::runtime_error("write-output");
    }
    Json samples = Json::array();
    for (double u : {0., .5, 1.})
        for (double v : {0., .5, 1.}) {
            auto p = spline->Value(u, v);
            samples.push_back({p.X(), p.Y(), p.Z()});
        }
    std::cout << Json{{"ok", true},
                      {"samples_mm", samples},
                      {"area_mm2", area},
                      {"thickness_mm", thickness},
                      {"step_measure", after}}
                     .dump()
              << std::endl;
}
} // namespace

int main(int argc, char** argv) try {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    check(args.size() == 3, "arguments");
    bool valid = false;
    const auto thickness = args.at(2).toDouble(&valid);
    check(valid, "thickness-mm");
    QFile input;
    check(input.open(stdin, QIODevice::ReadOnly), "stdin");
    auto bytes = input.read(8 * 1024 * 1024 + 1);
    check(bytes.size() <= 8 * 1024 * 1024, "size");
    auto net = Json::parse(bytes.constData(), bytes.constData() + bytes.size());
    convert(net, args.at(1), thickness);
    return 0;
} catch (const Standard_Failure&) {
    std::cerr << "occt\n";
    return 1;
} catch (const Json::exception&) {
    std::cerr << "control-net\n";
    return 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
