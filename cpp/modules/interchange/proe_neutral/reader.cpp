#include "reader.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <initializer_list>
#include <set>
#include <utility>

namespace zima::proe_neutral {
namespace {

using Text = std::string_view;

Text trim(Text t)
{
    const auto first = t.find_first_not_of(" \t\r");
    return first == Text::npos ? Text{} : t.substr(first, t.find_last_not_of(" \t\r") - first + 1);
}

Text take(Text& value, char delimiter)
{
    auto pos = value.find(delimiter);
    auto head = value.substr(0, pos);
    value = pos == Text::npos ? Text{} : value.substr(pos + 1);
    return head;
}

template<class T> T number(Text text, std::size_t line)
{
    T result{};
    text = trim(text);
    if (text.empty()) throw Error("missing-number", line);
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (ec != std::errc{} || end != text.data() + text.size() || !std::isfinite(result))
        throw Error("invalid-number", line);
    return result;
}

// One index over the original buffer. A subtree occupies [this, this + span).
// No copies of spline grids or recursion on untrusted nesting.
struct Row {
    Text text, comment;
    std::size_t line;
    std::size_t span = 1;

    Text key() const { auto s = text; return take(s, ' '); }
    Text value() const { auto s = text; take(s, ' '); return trim(s); }

    template<class F> void children(F visit) const
    {
        for (auto p = this + 1; p < this + span; p += p->span) visit(*p);
    }

    const Row* find(Text name, bool prefix = false) const
    {
        const Row* match = nullptr;
        children([&](const Row& row) {
            if (prefix ? row.key().starts_with(name) : row.key() == name) {
                if (match) throw Error("duplicate-field", row.line);
                match = &row;
            }
        });
        return match;
    }

    const Row& get(Text name) const
    {
        if (auto row = find(name)) return *row;
        throw Error("missing-field", line);
    }

    template<class T> T scalar(Text name) const
    {
        const Row& field = get(name);
        if (field.span != 1) throw Error("nested-scalar", field.line);
        return number<T>(field.value(), field.line);
    }

    std::size_t count() const
    {
        Text v = value();
        if (v.size() < 3 || v.front() != '[' || v.back() != ']') throw Error("array-header", line);
        auto n = number<std::size_t>(v.substr(1, v.size() - 2), line);
        if (n > 1'000'000) throw Error("array-limit", line);
        return n;
    }

    template<class F> void records(Text name, F visit) const
    {
        const Row* group = find(name);
        if (!group) return;
        auto left = group->count();
        group->children([&](const Row& row) {
            if (!left || row.key() != name || (!row.value().empty() && row.value() != "->"))
                throw Error("record-list", row.line);
            --left;
            visit(row);
        });
        if (left) throw Error("short-record-list", group->line);
    }

    template<class T> std::vector<T> array(std::size_t& budget) const
    {
        const auto n = count();
        if (n > budget) throw Error("expansion-limit", line);
        budget -= n;
        std::vector<T> result;
        bool first = true, more = true;
        children([&](const Row& row) {
            if (row.span != 1 || !more || (first && row.key() != key())) throw Error("array-row", row.line);
            Text data = first ? row.value() : row.text;
            first = false;
            if (data.empty()) throw Error("empty-row", row.line);
            more = data.ends_with(',');
            while (!data.empty()) {
                Text item = take(data, ',');
                const auto repeat = item.find('*') != Text::npos ? number<std::size_t>(take(item, '*'), row.line) : 1;
                if (!repeat || repeat > n - result.size()) throw Error("array-count", row.line);
                result.insert(result.end(), repeat, number<T>(item, row.line));
            }
        });
        if (result.size() != n || (n && more)) throw Error("short-array", line);
        return result;
    }

    template<class T, std::size_t N> std::array<T, N> fixed(Text name) const
    {
        std::size_t budget = N;
        auto data = get(name).array<T>(budget);
        if (budget) throw Error("wrong-arity", line);
        std::array<T, N> result;
        std::copy(data.begin(), data.end(), result.begin());
        return result;
    }
};

std::vector<Row> indexRows(Text text, Part& part, Text expected = "Neutral_part ->")
{
    if (!text.starts_with("#UGC:2 NEUTRAL 972 ")) throw Error("unsupported-header");
    if (text.size() > maxBytes || text.find('\0') != Text::npos) throw Error("invalid-input");
    part.header = trim(text.substr(0, text.find('\n')));
    std::vector<Row> rows;
    std::vector<std::size_t> stack;
    auto close = [&](std::size_t level) {
        while (stack.size() > level) {
            rows[stack.back()].span = rows.size() - stack.back();
            stack.pop_back();
        }
    };
    bool header = false, complete = false;
    for (std::size_t i = 1; !text.empty(); ++i) {
        Text line = trim(take(text, '\n'));
        if (line.empty()) continue;
        if (complete) throw Error("trailing-data", i);
        if (line.size() > 16384) throw Error("line-limit", i);
        if (line == "#-END_OF_UGC_HEADER") {
            if (header) throw Error("duplicate-header", i);
            header = true;
            continue;
        }
        if (header && rows.empty() && line.starts_with("#Pro/ENGINEER")) part.writer = line.substr(1);
        if (line == "#END_OF_UGC") { complete = true; continue; }
        if (line.starts_with('#')) {
            if (line.starts_with("# ") && !rows.empty()) rows.back().comment = trim(line.substr(2));
            continue;
        }
        const auto level = number<std::size_t>(take(line, ' '), i);
        line = trim(line);
        if (!header || line.empty() || level > stack.size() || level > 64 || rows.size() >= 1'000'000)
            throw Error("bad-structure", i);
        if (!level && (!rows.empty() || line != expected)) throw Error("unsupported-root", i);
        close(level);
        stack.push_back(rows.size());
        rows.push_back({line, {}, i});
    }
    close(0);
    if (!complete || rows.empty()) throw Error("incomplete-file");
    return rows;
}

const Row& geometry(const Row& row, Text prefix, std::string& kind)
{
    const Row* shape = row.find(prefix, true);
    if (!shape || shape->value() != "->" || !shape->key().ends_with(')'))
        throw Error("missing-geometry", row.line);
    kind = shape->key().substr(prefix.size(), shape->key().size() - prefix.size() - 1);
    if (kind.empty()) throw Error("empty-family", row.line);
    return *shape;
}

int uniqueId(const Row& row, std::set<int>& ids)
{
    const int id = row.scalar<int>("id");
    if (!ids.insert(id).second) throw Error("duplicate-id", row.line);
    return id;
}
} // namespace

bool isAssembly(std::string_view text)
{
    while (!text.empty()) {
        auto line = trim(take(text, '\n'));
        if (!line.empty() && line.front() != '#') return line == "0 Neutral_assem ->";
    }
    return false;
}

static double scale(Text name, double factor)
{
    if (name == "MM" && std::abs(25.4 * factor - 1.) <= 1e-12) return 1.;
    if (name == "INCH" && std::abs(factor - 1.) <= 1e-12) return 25.4;
    throw Error("unsupported-unit");
}

void normalizeMillimetres(Part& p)
{
    const double mm = scale(p.lengthUnit, p.inchesPerUnit);
    if (mm == 1.) return;
    auto convert = [mm](auto& xyz) { for (double& value : xyz) value *= mm; };
    for (auto& f : p.surfaces) {
        convert(f.origin);
        f.radius *= mm;
        if (f.kind == "plane") { convert(f.lo); convert(f.hi); }
        else { f.lo[1] *= mm; f.hi[1] *= mm; }
    }
    for (auto& e : p.edges) {
        if (e.kind == "line") { convert(e.a); convert(e.b); }
        else { convert(e.origin); e.radius *= mm; }
    }
    // Dimension values and mass properties remain source metadata. Geometry only.
    p.lengthUnit = "MM";
    p.inchesPerUnit = 1. / 25.4;
}

Assembly readAssembly(std::string_view text)
{
    Part header;
    const auto rows = indexRows(text, header, "Neutral_assem ->");
    const auto& root = rows.front();
    const auto& top = root.get("assem_top");
    Assembly result;
    root.children([](const Row& row) {
        if (row.key() != "assem_top" && row.key() != "members") throw Error("assembly-field", row.line);
    });
    top.children([](const Row& row) {
        if (row.key() == "surfaces" || row.key() == "edges" || row.key() == "quilts")
            throw Error("assembly-geometry", row.line);
    });
    top.records("units", [&](const Row& unit) {
        if (unit.scalar<int>("unit_type") != 0) return;
        if (result.mmPerUnit) throw Error("duplicate-unit", unit.line);
        result.mmPerUnit = scale(unit.get("name").value(), unit.scalar<double>("factor"));
    });
    if (!result.mmPerUnit) throw Error("missing-length-unit");
    std::set<int> ids, suppressed;
    top.records("features", [&](const Row& feature) {
        if (feature.scalar<int>("suppressed")) suppressed.insert(feature.scalar<int>("id"));
    });
    root.records("members", [&](const Row& row) {
        auto& m = result.members.emplace_back();
        m.id = uniqueId(row, ids);
        const auto type = row.scalar<int>("type");
        if ((type != 1 && type != 2) || suppressed.contains(m.id)) throw Error("unsupported-member", row.line);
        m.assembly = type == 1;
        m.name = row.get("name").value();
        if (m.name.empty() || m.name == "." || m.name == ".." ||
            m.name.find_first_of("/\\:*?\"<>|") != std::string::npos ||
            (row.find("family_name") && row.get("family_name").value() != m.name))
            throw Error("unsupported-member", row.line);
        m.x = row.fixed<double, 3>("e1");
        m.y = row.fixed<double, 3>("e2");
        m.z = row.fixed<double, 3>("e3");
        m.origin = row.fixed<double, 3>("origin");
        for (auto& coordinate : m.origin) coordinate *= result.mmPerUnit;
    });
    if (result.members.empty()) throw Error("empty-assembly");
    return result;
}

Part readPart(std::string_view text)
{
    Part part;
    const auto rows = indexRows(text, part);
    const auto& root = rows.front();
    auto fields = [&](const Row& parent, std::initializer_list<Text> allowed, Text variant = {}) {
        parent.children([&](const Row& row) {
            if (row.key() != variant && std::find(allowed.begin(), allowed.end(), row.key()) == allowed.end()) {
                if (part.unrecognized.size() >= 128) throw Error("unknown-field-limit", row.line);
                part.unrecognized.push_back({row.line, std::string(parent.key()), std::string(row.key())});
            }
        });
    };
    fields(root, {"revnum", "accuracy", "accuracy_is_relative", "outline", "mass_props", "time_stamp",
                  "colors", "dimensions", "features", "surfaces", "quilts", "edges", "datum_curves",
                  "datum_planes", "coord_systems", "units", "attributes", "layers", "views", "item_names"});
    if (root.find("accuracy")) {
        part.accuracy = root.scalar<double>("accuracy");
        part.relative = root.scalar<int>("accuracy_is_relative") != 0;
    }
    std::size_t budget = 4'000'000;
    part.revision = root.scalar<int>("revnum");
    if (auto mass = root.find("mass_props"); mass && mass->value() == "->") {
        part.massRevision = mass->scalar<int>("revnum");
        part.storedVolume = mass->scalar<double>("volume");
    }
    root.records("units", [&](const Row& row) {
        if (row.scalar<int>("unit_type") != 0) return;
        if (!part.lengthUnit.empty()) throw Error("duplicate-unit", row.line);
        part.lengthUnit = row.get("name").value();
        part.inchesPerUnit = row.scalar<double>("factor");
    });
    if (part.lengthUnit.empty() || part.inchesPerUnit <= 0) throw Error("missing-length-unit");
    root.records("dimensions", [&](const Row& row) {
        part.dimensions.push_back({std::string(row.get("name").value()), row.scalar<double>("value"),
                                   row.scalar<double>("tol_plus"), row.scalar<double>("tol_minus")});
    });
    std::set<int> featureIds, faceIds, edgeIds, quiltIds;
    root.records("features", [&](const Row& row) {
        auto& f = part.features.emplace_back();
        f.id = uniqueId(row, featureIds);
        f.label = row.comment;
        f.suppressed = row.scalar<int>("suppressed") != 0;
        if (auto field = row.find("dim_index")) {
            f.dimensionIndices = field->array<int>(budget);
            for (int i : f.dimensionIndices)
                if (i < 0 || std::size_t(i) >= part.dimensions.size()) throw Error("dimension-index", field->line);
        }
        // References can include datum or historical surfaces absent from the final solid.
        if (auto field = row.find("surface_ids")) f.surfaceIds = field->array<int>(budget);
    });
    auto surfaces = [&](const Row& parent, std::optional<int> quilt) {
        parent.records("surfaces", [&](const Row& row) {
            auto& s = part.surfaces.emplace_back();
            s.id = uniqueId(row, faceIds);
            s.quilt = quilt;
            s.orientation = row.scalar<int>("orient");
            s.lo = row.fixed<double, 2>("uv_min");
            s.hi = row.fixed<double, 2>("uv_max");
            row.records("loops", [&](const Row& loop) {
                fields(loop, {"edge_ids"});
                s.loops.push_back(loop.get("edge_ids").array<int>(budget));
            });
            const auto& shape = geometry(row, "surface(", s.kind);
            fields(row, {"id", "orient", "loops", "uv_min", "uv_max", "xyz_min", "xyz_max", "surface_type"},
                   shape.key());
            const auto type = row.scalar<int>("surface_type");
            if (s.kind == "plane" || s.kind == "cylinder") {
                if (type != (s.kind == "plane" ? 34 : 36)) throw Error("surface-type", row.line);
                fields(shape, {"origin", "e1", "e2", "e3"}, s.kind == "plane" ? "" : "radius");
                s.origin = shape.fixed<double, 3>("origin");
                s.x = shape.fixed<double, 3>("e1");
                s.y = shape.fixed<double, 3>("e2");
                s.z = shape.fixed<double, 3>("e3");
                if (s.kind == "cylinder") s.radius = shape.scalar<double>("radius");
            }
        });
    };
    surfaces(root, std::nullopt);
    root.records("quilts", [&](const Row& row) {
        part.quilts.push_back(uniqueId(row, quiltIds));
        surfaces(row, part.quilts.back());
    });
    root.records("edges", [&](const Row& row) {
        auto& e = part.edges.emplace_back();
        e.id = uniqueId(row, edgeIds);
        e.surfaces = row.fixed<int, 2>("surface_ids");
        e.directions = row.fixed<int, 2>("direction");
        const auto& curve = geometry(row, "curve(", e.kind);
        fields(row, {"id", "surface_ids", "direction", "uv_points", "curve_type", "uv_curves[0]",
                     "uv_curves[1]"}, curve.key());
        const auto type = row.scalar<int>("curve_type");
        if (e.kind == "line") {
            if (type != 2) throw Error("curve-type", row.line);
            fields(curve, {"end1", "end2"});
            e.a = curve.fixed<double, 3>("end1");
            e.b = curve.fixed<double, 3>("end2");
        } else if (e.kind == "arc") {
            if (type != 3) throw Error("curve-type", row.line);
            fields(curve, {"origin", "vector1", "vector2", "start_angle", "end_angle", "radius"});
            e.a = curve.fixed<double, 3>("vector1");
            e.b = curve.fixed<double, 3>("vector2");
            e.origin = curve.fixed<double, 3>("origin");
            e.start = curve.scalar<double>("start_angle");
            e.end = curve.scalar<double>("end_angle");
            e.radius = curve.scalar<double>("radius");
        }
    });
    for (const auto& surface : part.surfaces)
        for (const auto& loop : surface.loops)
            for (int id : loop)
                if (!edgeIds.contains(id)) throw Error("unknown-edge");
    return part;
}

} // namespace zima::proe_neutral
