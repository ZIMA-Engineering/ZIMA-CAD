#include <zima/interchange/neu.hpp>
#include <zima/interchange/interchange.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/kernel/imported_brep.hpp>
#include <zima/kernel/step_source_document.hpp>
#include "../proe_neutral/solid.hpp"

#include <gp_Quaternion.hxx>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <functional>
#include <numbers>
#include <set>

namespace zima::interchange {
namespace {
namespace fs = std::filesystem;
using namespace proe_neutral;

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    if (size <= 0 || size > std::streamoff(maxBytes)) throw Error("input-size");
    std::string text(static_cast<std::size_t>(size), '\0');
    if (!in.seekg(0) || !in.read(text.data(), size) || in.peek() != EOF) throw Error("input-read");
    return text;
}

[[noreturn]] void reject(const Error& error) {
    const std::string_view code = error.what();
    if (code == "unsupported-quilt" || code == "open-boundary")
        throw std::runtime_error("NEU contains a surface quilt or open boundaries. A closed solid is required.");
    if (code == "unsupported-member" || code == "assembly-field" || code == "assembly-geometry")
        throw std::runtime_error("Unsupported NEU assembly member or assembly geometry.");
    if (code == "unsupported-unit")
        throw std::runtime_error("NEU import requires millimetres or inches.");
    if (code == "unsupported-surface" || code == "unsupported-curve" || code == "unsupported-seam")
        throw std::runtime_error("NEU supports planes and cylinders trimmed by lines and circular arcs.");
    if (code == "input-size")
        throw std::runtime_error("Cannot read the NEU file. Check the file and the 64 MiB size limit.");
    throw std::runtime_error("Invalid or unsupported Pro/E Neutral data.");
}

std::string key(const fs::path& path) {
    auto name = document::path_to_utf8(path);
    for (char& ch : name) if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
    return name;
}

assembly::ComponentPlacement placement(const Member& m) {
    const auto vec = [](const Point& p){return gp_Vec(p[0],p[1],p[2]);};
    auto x = vec(m.x), y = vec(m.y), z = vec(m.z);
    if (std::abs(x.Magnitude()-1.) > 1e-9 || std::abs(y.Magnitude()-1.) > 1e-9 ||
        std::abs(x.Dot(y)) > 1e-9 || (x.Crossed(y)-z).Magnitude() > 1e-9)
        throw Error("unsupported-member");
    gp_Mat matrix;
    matrix.SetCols(x.XYZ(), y.XYZ(), z.XYZ());
    double a, b, c;
    gp_Quaternion(matrix).GetEulerAngles(gp_Extrinsic_XYZ, a, b, c);
    constexpr double degrees = 180. / std::numbers::pi;
    return {m.origin[0],m.origin[1],m.origin[2],a*degrees,b*degrees,c*degrees};
}
} // namespace

bool neutral_assembly(const fs::path& path) {
    // Identification for the target dialog only. The reader validates the full file.
    std::ifstream in(path, std::ios::binary);
    char header[16384];
    in.read(header, sizeof header);
    return proe_neutral::isAssembly({header, static_cast<std::size_t>(in.gcount())});
}

StepImportedPart import_neu_part(document::PartDocument doc,
        const std::vector<kernel::BodyResult>& previous, const fs::path& source,
        std::optional<double> mesh, std::stop_token stop) {
    if (mesh && (!std::isfinite(*mesh) || *mesh <= 0))
        throw std::invalid_argument("Import mesh deflection must be positive");
    kernel::check_step_cancelled(stop);
    kernel::FrozenStepComponent archive;
    try {
        auto text = read(source);
        if (isAssembly(text)) throw std::runtime_error("Open an Assembly to import a NEU assembly.");
        auto p = readPart(text);
        normalizeMillimetres(p);
        kernel::check_step_cancelled(stop);
        References refs;
        auto solid = buildSolid(p, &refs);
        archive = kernel::freeze_imported_brep(solid, refs);
    } catch (const Error& e) { reject(e); }
      catch (const Standard_Failure&) { throw std::runtime_error("Invalid or unsupported Pro/E Neutral data."); }
    kernel::check_step_cancelled(stop);
    const auto name = document::path_to_utf8(exchange_stem(source));
    auto container = document::PartDocument::create_imported_step_container(fs::absolute(source), {}, name);
    container.imported_step.mesh_deflection = mesh;
    container.imported_step.frozen_brep = std::move(archive.brep);
    container.imported_step.topology = std::move(archive.topology);
    auto graph = doc.body_history;
    auto id = document::create_origin_bound_body(graph, doc.document_id, name);
    graph.insert({document::PartHistoryKind::Feature, container.id});
    graph.move_body(id, 0);
    doc.history.push_back(std::move(container));
    doc.set_body_history(std::move(graph));
    auto calculated = kernel::OcctKernel{}.evaluate_history_incremental(doc.kernel_operations(), previous);
    kernel::check_step_cancelled(stop);
    return {std::move(doc), std::move(calculated), {}};
}

StepAssemblyImport import_neu_assembly(const fs::path& source, const fs::path& directory,
        const std::map<std::string,std::string>& precision, std::optional<double> mesh,
        std::stop_token stop) {
    // Resolve only files in this export set. Never open a path taken from a
    // member record. An unversioned name must select one definition.
    std::map<std::string, std::vector<fs::path>> files;
    for (const auto& entry : fs::directory_iterator(fs::absolute(source).parent_path())) {
        kernel::check_step_cancelled(stop);
        if (format_from_path(entry.path()) == Format::Neu && !entry.is_symlink() && entry.is_regular_file())
            files[key(exchange_stem(entry.path()))].push_back(entry.path());
    }
    StepAssemblyImport result;
    std::map<std::string, std::size_t> parts, assemblies;
    std::set<std::string> active;
    std::size_t uses = 0;
    std::function<assembly::PartOccurrence(const fs::path&, bool)> visit;
    visit = [&](const fs::path& path, bool isAssembly) {
        kernel::check_step_cancelled(stop);
        auto name = key(exchange_stem(path));
        if (++uses > 50000 || active.size() >= 64 || active.contains(name))
            throw std::runtime_error("Cyclic or oversized NEU assembly.");
        if (!isAssembly) {
            if (assemblies.contains(name)) throw Error("unsupported-member");
            auto [index, added] = parts.emplace(name, result.parts.size());
            if (added) {
                auto doc = document::PartDocument::create_default();
                doc.name = name;
                doc.document_precision = precision;
                auto part = import_neu_part(std::move(doc), {}, path, mesh, stop);
                part.path = directory / ("part-" + std::to_string(index->second + 1) + ".prtz");
                result.parts.push_back(std::move(part));
            }
            const auto& p = result.parts.at(index->second);
            auto snapshot = p.calculated.back();
            snapshot.body_boundaries.clear();
            snapshot.body_inputs.clear();
            return assembly::AssemblyDocument::create_part_occurrence(name, p.document.document_id,
                p.path, snapshot);
        }
        if (parts.contains(name)) throw Error("unsupported-member");
        if (!assemblies.contains(name)) {
            active.insert(name);
            auto record = readAssembly(read(path));
            auto doc = assembly::AssemblyDocument::create_default();
            doc.name = name;
            doc.document_precision = precision;
            for (const auto& m : record.members) {
                auto found = files.find(key(fs::u8path(m.name)));
                if (found == files.end())
                    throw std::runtime_error("Missing NEU member. Keep all exported files in the same folder.");
                if (found->second.size() != 1)
                    throw std::runtime_error("Ambiguous NEU member. Keep one revision per component in the export folder.");
                auto pose = placement(m);
                auto child = visit(found->second.front(), m.assembly);
                child.placement = pose;
                doc.components.push_back(std::move(child));
            }
            active.erase(name);
            assemblies.emplace(name, result.assemblies.size());
            result.assemblies.push_back({std::move(doc), directory /
                ("assembly-" + std::to_string(result.assemblies.size() + 1) + ".asmz")});
        }
        const auto& a = result.assemblies.at(assemblies.at(name));
        return assembly::AssemblyDocument::create_assembly_occurrence(name, a.document.document_id,
            a.path, a.document);
    };
    try {
        result.root_occurrence = visit(source, true);
        result.root_index = assemblies.at(key(exchange_stem(source)));
    } catch (const Error& e) { reject(e); }
      catch (const Standard_Failure&) { throw std::runtime_error("Invalid or unsupported Pro/E Neutral data."); }
    return result;
}
} // namespace zima::interchange
