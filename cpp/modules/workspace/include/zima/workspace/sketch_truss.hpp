#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/document/truss_definition.hpp>
namespace zima::document {struct MaterialData;}
#include <memory>
#include <map>
#include <array>
#include <span>
#include <string>
#include <vector>

namespace zima::workspace {
class Workspace;
namespace truss {
using Point=kernel::Vec3;
struct Source {
    std::string occurrence, document, sketch, segment;
    auto operator<=>(const Source&) const = default;
};
struct CircularPath {
    Point center{},normal{};
    double sweep{}; // Signed radians. Zero denotes a straight member.
    bool operator==(const CircularPath&) const = default;
};
Point on_path(Point a,Point b,const CircularPath&,double t);
struct RouteSpline;
struct Line {
    Source source;
    Point a,b;
    std::string first_point,second_point;
    CircularPath arc{};
    Point sketch_normal{}; // Frame source in Assembly space. Point extrusions have no support plane.
    std::shared_ptr<const RouteSpline> spline{};
};
struct MaterialInput {
    document::MemberMaterial material;
    double young_MPa{};
    std::optional<double> expansion_per_K;
    void assign(document::TrussSection&) const;
};
std::optional<MaterialInput> member_material(const document::MaterialData&,bool from_part,unsigned axis=1);
struct SketchInput {
    std::string name, id;
    std::vector<Line> lines;
    // UI grouping only. Bindings still identify the sketch and full occurrence.
    std::string owner,body,body_name;
    // On the first eligible sketch of a Body only. A face pick may identify
    // a feature in a closed Part, so resolve its Body while the Part is live.
    std::vector<std::string> body_features;
    std::array<std::optional<MaterialInput>,3> materials{};
};
struct Occurrence {
    std::string name, path, document;
};
std::vector<Occurrence> occurrences(const Workspace&,const std::string& root);
std::vector<SketchInput> sketches(const Workspace&,const std::string& root,const Occurrence&);
struct Member {
    Source source;
    std::size_t a,b;
    double begin,end; // Parameters on the authored segment.
    CircularPath arc{};
    bool operator==(const Member&) const = default;
};
struct Mesh {
    std::vector<Point> nodes;
    std::vector<Member> members;
};
inline constexpr double tolerance_mm=1e-6;
Mesh split(std::span<const Line>,bool join_crossings=true);
// Distinct paths between the same two nodes (e.g. complementary half arcs)
// are separate manufactured members. Keep the FEM connectivity check intact.
Mesh split_frame_paths(std::span<const Line>);

struct Section {double young_MPa{},area_mm2{};document::MemberTemperature temperature{};};
using Vector=std::array<double,3>;
struct Condition {std::array<bool,3> fixed{};Vector force_N{};};
struct Result {
    std::vector<Vector> displacement_mm, reaction_N;
    std::vector<double> axial_N;
};
Result solve(const Mesh&,std::span<const Section>,std::span<const Condition>);
using Definition=document::TrussDefinition;
// Cable result metadata on a single bound mesh. Keys are member indices in
// that mesh, values are initial tensile forces (N) at zero displacement.
using CableForces=std::map<std::size_t,double>;
Point gravity_direction(const document::MemberGravity&);
// Material-backed members and point masses have known masses. Numeric
// sections use the caller's fallback density, including in older studies.
struct MassSummary {
    double fixed_kg{},volume_m3{},points_kg{};
    Point fixed_moment{},volume_moment{};
    double kg(double density)const{return fixed_kg+volume_m3*density;}
    Point centroid_mm(double density)const;
};
MassSummary mass_summary(const Mesh&,const Definition&);
double member_mass_kg(const Mesh&,const Definition&);
// Particular solution of a uniform body load between two FE stations.
// Displacements in mm multiply t(1-t) and t²(1-t)² respectively.
struct SpanWeight {
    Point axial{},bending{};
};
struct FrameResult : Result {
    std::vector<std::vector<SpanWeight>> weight;
    CableForces cables;
    std::vector<Vector> rotation_rad, reaction_Nmm;
    std::vector<bool> hinged;
    // Local end actions applied to each member, in its right-handed section axes.
    std::vector<std::array<Vector,2>> end_moment_Nmm;
    std::vector<std::vector<Vector>> arc_displacements,arc_rotations;
};
FrameResult solve_frame(const Mesh&,const Definition&,double maximum_angle_deg=2.5);
bool has_cables(const Definition&);
struct Edit {
    std::string root;
    std::shared_ptr<const int> identity;
    std::uint64_t generation{};
    std::optional<Definition> initial;
    unsigned study_id{};
};
// Zero reserves the next unused ID for a new study. Existing studies are addressed explicitly.
Edit prepare(const Workspace&,const std::string&,unsigned study_id=1);
bool commit(Workspace&,const Edit&,const std::optional<Definition>&);
// Bind conditions to source topology, never to the displayed row or a nearest point.
Definition bindings(std::span<const Line>,const Mesh&,bool,const Definition* previous=nullptr);
} // namespace truss
} // namespace zima::workspace
