#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <memory>
#include <vector>
#include <optional>
#include <string>

namespace zima::assembly {

struct WeldFace {
    std::string occurrence,document,owner,key;
    // Relative InstancePath inside an Assembly pattern. The owning history
    // dependency stays on the immediate component in occurrence.
    std::string pattern_path;
    [[nodiscard]] bool same_part(const WeldFace& other)const {
        return occurrence==other.occurrence&&pattern_path==other.pattern_path;
    }
    bool operator==(const WeldFace&) const = default;
};

struct WeldLimit : WeldFace {
    enum class Mode { TrimToPlane, PlaneStation, Edge, Vertex };
    Mode mode{Mode::TrimToPlane};
    WeldLimit(const WeldFace& source,Mode selected=Mode::TrimToPlane):WeldFace(source),mode(selected){}
    [[nodiscard]] bool planar() const { return mode==Mode::TrimToPlane||mode==Mode::PlaneStation; }
    bool operator==(const WeldLimit&) const = default;
};

struct WeldDefinition {
    enum class Kind { Fillet, Butt, Spot, FlareBevel, FlareV, SingleV, SingleBevel, Seam };
    Kind kind{Kind::Fillet};
    std::array<WeldFace,2> faces;
    std::string material;
    double density_kg_m3{};
    double size{4}; // Effective throat for fillet, butt depth or spot diameter.
    double crown{}; // Signed face sagitta. Negative is concave, zero is flat.
    bool reverse{};
    bool opposite{}; // Start a butt fill from the other rim.
    bool full{true};
    double offset{},length{40},pitch{70};
    unsigned count{1};
    // Centre of the row relative to the contact centroid in the first
    // occurrence's contact frame. Angle in degrees, pitch centre to centre.
    double spot_x{},spot_y{},spot_angle{};
    bool centred{}; // Centre the whole intermittent run on the current seam.
    // Consecutive pairs keep the same two immediate occurrences in the same order.
    std::vector<std::array<WeldFace,2>> continuation;
    std::vector<unsigned> pointed; // Index of the segment ending at this corner.
    bool to_rim{};
    bool blend{};
    std::string seam_sketch; // Native Assembly sketch, size is the full contact width.
    // Limits are independent of the two bonded faces. The selected geometry
    // may belong to a third occurrence and must never become a FEM bond.
    std::array<std::optional<WeldLimit>,2> end_faces{};
    [[nodiscard]] bool limited() const { return end_faces[0]||end_faces[1]; }
    [[nodiscard]] bool is_seam() const { return kind==Kind::Seam; }
    [[nodiscard]] bool resistance() const { return is_spot()||is_seam(); }
    [[nodiscard]] double run_length() const { return length+(double(count)-1.)*pitch; }
    [[nodiscard]] double start_offset(double span) const {
        return full?0.:(centred?(span-run_length())/2.:offset);
    }
    [[nodiscard]] bool is_spot()const{return kind==Kind::Spot;}
    [[nodiscard]] bool is_flare() const { return kind==Kind::FlareBevel||kind==Kind::FlareV; }
    [[nodiscard]] bool is_groove() const { return kind==Kind::SingleV||kind==Kind::SingleBevel; }
    bool operator==(const WeldDefinition&) const = default;
};

// Unit vectors in the immediate owning Assembly. Keep a last valid frame for
// repair. A failed operation never contributes its previous solid to totals.
struct WeldEndPlane {
    kernel::Vec3 origin,normal;
};
struct WeldRoute {
    kernel::Vec3 start,tangent,first,second;
    double span{},gap{},depth{};
    // For flare welds the frame starts on support 1 at the root. The
    // first axis points across the gap, the second towards the exposed face.
    std::array<double,2> radii{}; // A plane has zero radius.
    double limit{}; // Available flare depth on the trimmed supports.
    kernel::Vec3 centre,axis;
    double angle{}; // Circular fillet path in radians, positive about axis.
    std::vector<WeldRoute> following;
    bool closed{};
    std::array<double,2> slopes{}; // Planar bevel run per unit of fill depth.
    std::vector<std::vector<kernel::Vec3>> outline; // Display only, derived from the exact end-face overlap.
    std::array<std::optional<WeldEndPlane>,2> end_planes{};
};
// Two planar contact rectangles for each straight deposit segment.
// The vectors span the full length and contact width from the same corner.
struct WeldStrip {
    kernel::Vec3 start,along,across;
};
using WeldContacts=std::array<WeldStrip,2>;
// Exact planar interface on a disposable FEM input, never a tessellated reference.
struct WeldPatch { unsigned side{}; double area{}; std::string brep; };
struct WeldSpot {
    kernel::Vec3 centre,normal;
    double radius{};
};
using WeldSpots=std::shared_ptr<const std::vector<WeldSpot>>;
// Preview and approved contacts use the same analytic definition. The last
// frame alone never authorizes bonding an unresolved weld.
std::vector<WeldSpot> spot_discs(const WeldDefinition&,const WeldRoute&);
std::vector<kernel::ViewerEdge> spot_wires(const std::vector<WeldSpot>&,const std::string&);
struct Weld {
    std::string id;
    WeldDefinition definition;
    std::optional<WeldRoute> route;
    std::optional<kernel::BodySnapshot> solid;
    bool suppressed{};
    WeldSpots spots;
    bool interface_only{};
    std::shared_ptr<const WeldPatch> seam_patch;
    // A non-null vector replaces the nominal discs after a material cut.
    // An empty vector records complete removal without losing the definition.
    std::shared_ptr<const std::vector<WeldPatch>> trimmed_spots;
    bool trimmed_solid{};
    [[nodiscard]] bool calculated()const{return definition.is_spot()?bool(spots):trimmed_solid||interface_only||bool(solid);}
    void invalidate(){trimmed_spots.reset();trimmed_solid=false;solid.reset();spots.reset();seam_patch.reset();interface_only=false;}
    [[nodiscard]] bool removed() const {return (trimmed_spots&&trimmed_spots->empty())||(trimmed_solid&&!solid);}
    [[nodiscard]] double mass_kg() const {
        return solid&&!suppressed?std::abs(solid->scene_independent_data().volume)*definition.density_kg_m3*1e-9:0.;
    }
};
std::vector<kernel::ViewerEdge> spot_wires(const Weld&);
}
