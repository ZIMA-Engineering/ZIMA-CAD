#pragma once
#include <zima/workspace/sketch_truss.hpp>
#include <optional>
#include <set>
#include <array>
#include <string_view>

namespace zima::assembly {class AssemblyDocument;}
namespace zima::document {struct ConstructionObject;}
namespace zima::workspace::truss {
struct RouteSpline {
    std::shared_ptr<const document::ConstructionObject> path;
    std::vector<std::string> segment_keys;
    double length{};
    // Only the display uses these samples. Stock length and the native
    // sweep are derived from the analytical cubic spans and authored Points.
    struct Station {Point point,tangent,normal;};
    std::vector<Station> display;
};
}
namespace zima::workspace::frame {
using truss::Point;
using truss::Line;
// Read-only layout geometry in the active Assembly's coordinate system.
struct SketchSource {
    std::string id, name; // Persistent frame key and display label.
    std::string sketch, occurrence; // Native Sketch ID and path relative to the active Assembly.
    std::vector<Line> lines;
};
std::vector<SketchSource> sketch_sources(const Workspace&,const std::string& root,
                                         const assembly::AssemblyDocument* refreshed=nullptr);
enum class Joint { Free, Mitre, Tee, Vee, Cross, Radial, Manual };
struct Node {
    Point location;
    Joint kind{Joint::Free};
    std::vector<std::size_t> sources; // Inside brace last. Interior junctions use circular order.
    std::optional<std::size_t> through;
    double gap_mm{};
    std::optional<std::size_t> brace; // Third end inside an outer corner.
    double brace_gap_mm{};
    std::optional<std::size_t> extended; // At a two-end corner, this source reaches the outside of its peer.
    std::size_t station{}; // Two complementary arcs can share both endpoints.
    std::optional<std::size_t> corner_arc; // Terminal line/arc junction, through by default.
    std::optional<std::size_t> crown_post; // Radial post between two braces under a continuous arch.
    void set_arc_mitre(bool enabled){
        kind=enabled?Joint::Mitre:Joint::Tee;
        through=enabled?std::nullopt:corner_arc;
    }
};
inline constexpr std::array<std::string_view,7> tube_families{
    "01-STRUCTURAL/CHS-EN10219","02-SEAMLESS/PT-EN10216-1","03-WELDED/PT-EN10217-1",
    "05-OTHER/CHS-EN10210","05-OTHER/PT-EN10305-1","05-OTHER/PT-EN10255","05-OTHER/PT-CSN425715"};
struct Section {
    std::string stock; // Profile and material identity.
    double width_mm{}, height_mm{};
    bool operator==(const Section&) const = default;
    bool tube()const{
        const auto separator=stock.find(' ');
        if(separator==std::string::npos)return false;
        const auto code=std::string_view(stock).substr(0,separator);
        for(auto path:tube_families)if(path.substr(path.find('/')+1)==code)return true;
        return false;
    }
};
struct Position {
    std::size_t source, first, last;
    auto operator<=>(const Position&) const = default;
};
struct Settings {
    Section section;
    std::array<double,2> correction_mm{}; // Positive extends that end.
    bool quarter_turn{};
    double height_offset_mm{};
    double roll_degrees{};
    std::array<std::optional<double>,2> profile_gap_mm{};
    double angle() const {return quarter_turn?90.:roll_degrees;}
    void set_angle(double degrees){quarter_turn=degrees==90.;roll_degrees=quarter_turn?0.:degrees;}
    double sine() const;
    double cosine() const;
    double width() const;
    double depth() const;
};
struct Layout {
    std::vector<Line> lines;
    std::vector<Node> nodes;
    std::vector<std::vector<std::size_t>> stations;
    Point normal;
    bool spatial{}; // Non-coplanar independent members or a connected tube route.
    bool independent{};
    std::set<std::size_t> inactive;
};
struct Member {
    Position position;
    Settings settings;
    Point midpoint, tangent, transverse;
    std::vector<Point> outline; // Nominal envelope clipped by both end planes.
    std::array<double,2> reach_mm; // From midpoint to cut on the centre line.
    std::array<double,2> slope; // Signed outward reach per unit of transverse displacement.
    bool manual{};
    struct EndPlane {double reach, slope;bool operator==(const EndPlane&) const = default;};
    std::array<std::optional<EndPlane>,2> second_cut;
    double bend_radius_mm{}; // Positive towards transverse, zero for straight stock.
    double endpoint_reach_mm{}; // Uncorrected half length to the authored end station.
    // Circle centre in (outward reach, transverse) coordinates of a post.
    // The branch selects the side facing the post, independent of line order.
    struct EndCircle {
        double axial,across,radius,branch;
        double reach(double y) const;
        bool operator==(const EndCircle&) const = default;
    };
    std::array<std::optional<EndCircle>,2> circular_cut;
    // Straight tube stock ends on the plane through the mating axis.
    // The following native cuts remove the section inside each cylinder.
    struct Saddle {
        double radius,slope;
        bool operator==(const Saddle&) const = default;
    };
    std::array<std::vector<Saddle>,2> saddles;
    struct Cope {
        Section section;
        double angle, slope, gap, depth_shift, radius, across_sign, depth_sign;
        double axial_offset{}; // Mating axis relative to the primary cap at a V.
        bool operator==(const Cope&) const = default;
    };
    std::array<std::vector<Cope>,2> copes; // One support, or both rails at an inside corner.
    bool has_copes()const{return !copes[0].empty()||!copes[1].empty();}
    // Signed displacement of the cut plane along the outward end tangent.
    std::array<std::optional<double>,2> arc_mitre;
    // Azimuth about the stock axis measured from transverse towards tangent × transverse.
    // Derived separately at each end from the incident authored directions.
    std::array<double,2> cut_azimuth{};
    // Derived only from the current layout. A split piece keeps its original
    // branch end. The opposite wall of the through run must remain intact.
    struct Tee {std::size_t through;Point point;};
    std::array<std::optional<Tee>,2> tees{};
    struct Opening {double station,angle,radius,depth;};
    std::vector<Opening> openings;
    std::shared_ptr<const truss::RouteSpline> spline{};
    double arc_reach(int end,double across) const;
    double arc_cut_margin(int end) const;
    double arc_blank_reach(int end) const;
    double rim_reach(int end,double across,double depth) const;
    double span_mm() const { return reach_mm[0]+reach_mm[1]; }
    double blank_mm() const;
};
double path_length(const Line&);
Point path_tangent(const Line&,double fraction);
Layout prepare(std::span<const Line>,bool routing=false);
// Keep authored line, station and working-plane identities while changing
// which members contribute to each joint.
void classify_joints(Layout&,bool routing=false);
bool can_extend(const Layout&,const Node&);
std::vector<Member> solve(const Layout&, const Settings& defaults,
                          const std::map<Position,Settings>& overrides={});
// Signed normal distances from the common mitre plane, in Node::sources order.
std::array<double,2> mitre_gaps(const Node&,std::span<const Member>);
void set_mitre_gaps(Node&,std::span<const Member>,std::map<Position,Settings>&,
                    std::array<double,2> distances);
struct Match {
    bool reverse_ends{}, reverse_width{};
    int orientation()const{return 1+int(reverse_ends)+2*int(reverse_width);}
    static Match from_orientation(int code){return {bool((code-1)&1),bool((code-1)&2)};}
};
// Match the design cuts. A nonzero orientation checks that specific placement.
std::optional<Match> match(const Member&,const Member&,int orientation=0);
std::vector<std::size_t> find_matches(std::span<const Member>);
} // namespace zima::workspace::frame
