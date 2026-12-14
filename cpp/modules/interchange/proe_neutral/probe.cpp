#include "solid.hpp"

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <TopExp.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryFile>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

namespace {
using namespace zima::proe_neutral;
using Json = nlohmann::json;

Json inventory(const Part& p)
{
    Json dims = Json::array(), features = Json::array();
    std::map<std::string, int> surfaces, curves;
    for (const auto& d : p.dimensions)
        dims.push_back({{"name", d.name}, {"value", d.value}, {"plus", d.plus}, {"minus", d.minus}});
    for (const auto& f : p.features)
        features.push_back({{"id", f.id}, {"label", f.label}, {"suppressed", f.suppressed},
                            {"dim_index", f.dimensionIndices}, {"surface_ids", f.surfaceIds}});
    std::size_t loops = 0, uses = 0, freeSides = 0;
    std::map<std::pair<int, int>, int> incidence;
    std::set<int> present;
    for (const auto& f : p.surfaces) {
        ++surfaces[f.kind];
        present.insert(f.id);
        loops += f.loops.size();
        for (const auto& loop : f.loops) {
            uses += loop.size();
            for (int id : loop) ++incidence[{id, f.id}];
        }
    }
    for (const auto& e : p.edges) {
        ++curves[e.kind];
        for (int side : e.surfaces) {
            if (side == -1) ++freeSides; // Absent adjacent surface on a quilt boundary
            else --incidence[{e.id, side}];
        }
    }
    for (auto& f : features) {
        std::size_t matches = 0;
        for (const auto& id : f["surface_ids"]) matches += present.contains(id.get<int>());
        f["final_surface_matches"] = matches;
    }
    Json out{{"revision", p.revision}, {"length_unit", p.lengthUnit}, {"dimensions", std::move(dims)},
             {"features", std::move(features)}, {"quilts", p.quilts}, {"surfaces", surfaces}, {"edges", curves}};
    out["header"] = p.header;
    out["writer"] = p.writer;
    if (p.accuracy) out["accuracy"] = {{"value", *p.accuracy}, {"relative", p.relative}};
    out["loops"] = loops;
    out["edge_uses"] = uses;
    out["free_sides"] = freeSides;
    out["incidence_mismatches"] = std::count_if(incidence.begin(), incidence.end(),
        [](const auto& entry) { return entry.second != 0; });
    for (const auto& field : p.unrecognized)
        out["unrecognized"].push_back({{"parent", field.parent}, {"key", field.key}, {"line", field.line}});
    if (p.massRevision)
        out["stored_mass"] = {{"revision", *p.massRevision}, {"volume", *p.storedVolume},
                              {"same_revision", *p.massRevision == p.revision}};
    return out;
}

int count(const TopoDS_Shape& solid, TopAbs_ShapeEnum type)
{
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> shapes;
    TopExp::MapShapes(solid, type, shapes);
    return shapes.Extent();
}

double volume(const TopoDS_Shape& solid)
{
    GProp_GProps props;
    BRepGProp::VolumeProperties(solid, props, 1e-10, true);
    if (!std::isfinite(props.Mass()) || props.Mass() <= 0.) throw Error("invalid-volume");
    return props.Mass();
}

std::array<double, 6> bounds(const TopoDS_Shape& solid)
{
    Bnd_Box box;
    BRepBndLib::AddOptimal(solid, box, false, false);
    std::array<double, 6> b;
    box.Get(b[0], b[1], b[2], b[3], b[4], b[5]);
    return b;
}

void exportVerified(const TopoDS_Solid& solid, const QString& destination, Json& result)
{
    if (!destination.endsWith(".step", Qt::CaseInsensitive) && !destination.endsWith(".stp", Qt::CaseInsensitive))
        throw Error("output-extension");
    if (QFile::exists(destination)) throw Error("output-exists");
    std::stringstream stream;
    STEPControl_Writer writer;
    if (writer.Transfer(solid, STEPControl_AsIs) != IFSelect_RetDone ||
        writer.WriteStream(stream) != IFSelect_RetDone || !stream) throw Error("step-write");
    STEPControl_Reader reader;
    if (reader.ReadStream("neutral.step", stream) != IFSelect_RetDone || reader.TransferRoots() != 1)
        throw Error("step-read");
    const auto back = reader.OneShape();
    if (back.IsNull() || count(back, TopAbs_SOLID) != 1 || !BRepCheck_Analyzer(back).IsValid())
        throw Error("step-invalid");
    const double v = volume(back);
    if (std::abs(v - volume(solid)) > 0.02) throw Error("step-volume");
    const auto before = bounds(solid), after = bounds(back);
    for (std::size_t i = 0; i < before.size(); ++i)
        if (std::abs(before[i] - after[i]) > 1e-6) throw Error("step-extents");

    // Same-directory rename refuses replacement and never publishes a partial transfer.
    QTemporaryFile output(destination + ".XXXXXX");
    const auto bytes = stream.view();
    if (!output.open() || output.write(bytes.data(), bytes.size()) != static_cast<qint64>(bytes.size()) ||
        !output.flush() || !output.rename(destination)) throw Error("output-failed");
    output.setAutoRemove(false);
    result["step_volume_mm3"] = v;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    Json report;
    try {
        if (args.size() < 2 || args.size() > 3) throw Error("arguments");
        QFile source(args[1]);
        if (!source.open(QIODevice::ReadOnly)) throw Error("input-open");
        const auto data = source.read(maxBytes + 1);
        if (source.error() != QFileDevice::NoError) throw Error("input-read");
        const auto part = readPart({data.constData(), std::size_t(data.size())});
        report = inventory(part);
        if (args.size() == 3) {
            Message::DefaultMessenger()->ChangePrinters().Clear();
            const auto body = buildSolid(part);
            report["body"] = {{"faces", count(body, TopAbs_FACE)}, {"edges", count(body, TopAbs_EDGE)},
                              {"bounds_mm", bounds(body)}, {"volume_mm3", volume(body)}};
            exportVerified(body, args[2], report);
        }
    } catch (const Error& e) {
        report["error"] = e.what();
        if (e.line) report["line"] = e.line;
    } catch (const Standard_Failure&) {
        report["error"] = "kernel-failure";
    } catch (const std::exception&) {
        report["error"] = "probe-failure";
    }
    std::cout << report.dump(2, ' ', false, Json::error_handler_t::replace) << '\n';
    return report.contains("error") ? 1 : 0;
}
