#include "solid.hpp"

#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>

#include <cmath>
#include <iostream>
#include <numbers>
#include <sstream>

namespace {
using namespace zima::proe_neutral;

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class F> void reject(const char* expected, F action)
{
    try {
        action();
    } catch (const Error& e) {
        if (e.what() == std::string_view(expected)) return;
        throw;
    }
    throw std::runtime_error(expected);
}

// Independent, synthetic annulus. Two half cylinders per wall with shared
// generatrices. Use opposite loop order on the two caps, with the hole first
// on one. No production files or full feature history required.
std::string annulus()
{
    std::ostringstream s;
    s << R"(#UGC:2 NEUTRAL 972 500
#-END_OF_UGC_HEADER
0 Neutral_part ->
1 revnum 9
1 mass_props ->
2 revnum 2
2 volume 999.
1 units [1]
2 units
3 name MM
3 factor 0.039370078740157
3 unit_type 0
1 dimensions [1]
2 dimensions
3 name d120
3 value 4.
3 tol_plus 0.01
3 tol_minus 0.01
1 features [1]
2 features
# Cut
3 id 77
3 suppressed 0
3 dim_index [1]
4 dim_index 0
3 surface_ids [2]
4 surface_ids 5,
4 6
1 surfaces [6]
)";
    for (int id = 1; id <= 6; ++id) {
        s << "2 surfaces\n3 id " << id << "\n3 orient " << ((id == 1 || id > 4) ? -1 : 1) << '\n';
        if (id <= 2) {
            s << "3 uv_min [2]\n4 uv_min 2*-7.\n3 uv_max [2]\n4 uv_max 2*7.\n3 loops [2]\n";
            for (auto loop : (id == 1 ? std::array{"5,6", "1,2"} : std::array{"3,4", "7,8"}))
                s << "4 loops\n5 edge_ids [2]\n6 edge_ids " << loop << '\n';
            s << "3 surface_type 34\n3 surface(plane) ->\n";
        } else {
            const char* loops[] = {"3,10,1,9", "4,9,2,10", "5,12,7,11", "6,11,8,12"};
            s << "3 uv_min [2]\n4 uv_min " << (id % 2 ? "0." : "3.141592653589793") << ",0.\n"
              << "3 uv_max [2]\n4 uv_max " << (id % 2 ? "3.141592653589793" : "6.283185307179586")
              << ",5.\n3 loops [1]\n4 loops\n5 edge_ids [4]\n6 edge_ids " << loops[id - 3]
              << "\n3 surface_type 36\n3 surface(cylinder) ->\n4 radius " << (id <= 4 ? 7 : 2) << '\n';
        }
        s << "4 origin [3]\n5 origin 2*0.," << (id == 2 ? 5 : 0)
          << "\n4 e1 [3]\n5 e1 1.,2*0.\n4 e2 [3]\n5 e2 0.,1.,0.\n4 e3 [3]\n5 e3 2*0.,1.\n";
    }
    s << "1 edges [12]\n";
    const char* sides[] = {"1,3", "1,4", "2,3", "2,4", "1,5", "1,6", "2,5", "2,6",
                           "3,4", "3,4", "5,6", "5,6"};
    const int signs[] = {1, 1, -1, -1, -1, -1, 1, 1, 1, -1, -1, 1};
    for (int i = 0; i < 12; ++i) {
        s << "2 edges\n3 id " << i + 1 << "\n3 surface_ids [2]\n4 surface_ids " << sides[i]
          << "\n3 direction [2]\n4 direction " << signs[i] << ',' << -signs[i] << '\n';
        if (i < 8) {
            s << "3 curve_type 3\n3 curve(arc) ->\n4 origin [3]\n5 origin 2*0.," << (i & 2 ? 5 : 0)
              << "\n4 radius " << (i < 4 ? 7 : 2)
              << "\n4 vector1 [3]\n5 vector1 1.,2*0.\n4 vector2 [3]\n5 vector2 0.,1.,0.\n"
              << "4 start_angle " << (i % 2 ? "3.141592653589793" : "0.")
              << "\n4 end_angle " << (i % 2 ? "6.283185307179586" : "3.141592653589793") << '\n';
        } else {
            const int x = (i < 10 ? 7 : 2) * (i % 2 ? -1 : 1);
            s << "3 curve_type 2\n3 curve(line) ->\n4 end1 [3]\n5 end1 " << x
              << ",2*0.\n4 end2 [3]\n5 end2 " << x << ",0.,5.\n";
        }
    }
    return s.str() + "#END_OF_UGC\n";
}

void contract()
{
    const auto text = annulus();
    auto p = readPart(text);
    require(p.dimensions.size() == 1 && p.dimensions[0].name == "d120" && p.dimensions[0].value == 4.,
            "dimension");
    require(p.features.size() == 1 && p.features[0].label == "Cut" &&
            p.features[0].dimensionIndices == std::vector<int>{0} &&
            p.features[0].surfaceIds == std::vector<int>{5, 6}, "feature");
    require(p.massRevision == 2 && p.revision == 9 && p.storedVolume == 999., "mass-revision");
    References refs;
    auto solid = buildSolid(p, &refs);
    require(refs.size() == 26 && refs.contains("neu:face:1") && refs.contains("neu:edge:1"), "bindings");
    GProp_GProps props;
    BRepGProp::VolumeProperties(solid, props, 1e-10, true);
    require(std::abs(props.Mass() - 225. * std::numbers::pi) < 1e-7, "volume");
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> map;
    TopExp::MapShapes(solid, TopAbs_EDGE, map);
    require(map.Extent() == 12, "shared-edges");
    BRepClass3d_SolidClassifier classifier(solid);
    for (double z : {0.01, 2.5, 4.99}) {
        for (double y : {-7.01, -6.99, -2.01, -1.99, 0., 1.99, 2.01, 6.99, 7.01}) {
            classifier.Perform({0., y, z}, 1e-7);
            const bool inside = 2 < std::abs(y) && std::abs(y) < 7;
            require(classifier.State() == (inside ? TopAbs_IN : TopAbs_OUT), "section");
        }
    }
    auto bad = [&](const char* code, std::string_view from, std::string_view to) {
        auto copy = text;
        copy.replace(copy.find(from), from.size(), to);
        reject(code, [&] { (void)buildSolid(readPart(copy)); });
    };
    bad("unsupported-header", "NEUTRAL", "PART");
    reject("unsupported-header", [] { (void)readPart(std::string("#UGC:2 PART 1374 ") + '\0'); });
    reject("invalid-input", [&] { (void)readPart(text + '\0'); });
    bad("unsupported-root", "Neutral_part", "Neutral_assembly");
    bad("incomplete-file", "#END_OF_UGC", "");
    bad("trailing-data", "#END_OF_UGC", "#END_OF_UGC\n1 extra 1");
    bad("duplicate-field", "1 revnum 9", "1 revnum 9\n1 revnum 10");
    bad("invalid-number", "3 value 4.", "3 value nan");
    bad("array-count", "2*-7.", "999999999*-7.");
    bad("short-record-list", "1 features [1]", "1 features [2]");
    bad("dimension-index", "4 dim_index 0", "4 dim_index 1");
    bad("unrecognized-field", "1 revnum 9", "1 revnum 9\n1 extra_solid ->");
    bad("unrecognized-field", "4 radius 7", "4 radius 7\n4 alternate_frame ->");
    bad("unsupported-unit", "name MM", "name INCH");
    bad("unknown-edge", "6 edge_ids 5,6", "6 edge_ids 5,77");
    bad("duplicate-id", "3 id 2\n", "3 id 1\n");
    bad("open-boundary", "4 surface_ids 1,3", "4 surface_ids 1,-1");
    bad("edge-incidence", "4 surface_ids 1,3", "4 surface_ids 1,5");
    bad("unsupported-edge-sides", "4 direction 1,-1", "4 direction 1,1");
    bad("disconnected-loop", "5 end2 7,0.,5.", "5 end2 7,0.,6.");
    bad("invalid-handedness", "5 e3 2*0.,1.", "5 e3 2*0.,-1.");
    bad("off-axis-arc", "4 radius 7", "4 radius 8");
    bad("cylinder-trim", "3.141592653589793,5.", "3.,5.");
    bad("unsupported-curve", "curve(arc)", "curve(spline)");
    bad("unsupported-surface", "surface(plane)", "surface(spl_srf)");
    bad("unsupported-quilt", "1 surfaces [6]", "1 quilts [1]\n2 quilts ->\n3 id 10\n1 surfaces [6]");
}
} // namespace

int main()
{
    try {
        contract();
        const std::string source = R"(#UGC:2 NEUTRAL 972 500
#-END_OF_UGC_HEADER
0 Neutral_assem ->
1 assem_top ->
2 units [1]
3 units
4 name INCH
4 factor 1.
4 unit_type 0
1 members [1]
2 members ->
3 id 1
3 type 1
3 name SUB
3 e1 [3]
4 e1 1.,2*0.
3 e2 [3]
4 e2 2*0.,1.
3 e3 [3]
4 e3 0.,-1.,0.
3 origin [3]
4 origin 2*0.,12.
#END_OF_UGC
)";
        require(isAssembly(source) && !isAssembly(annulus()), "kind");
        auto a = readAssembly(source);
        require(a.members.size()==1 && a.members[0].assembly && a.members[0].name=="SUB" &&
            a.members[0].y[2]==1 && std::abs(a.members[0].origin[2]-304.8)<1e-10,"assembly");
        auto copy=source;
        copy.replace(copy.find("SUB"),3,"../SUB");
        reject("unsupported-member",[&]{(void)readAssembly(copy);});
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
