#pragma once
#include <zima/cam/press_brake.hpp>
#include <TopoDS_Shape.hxx>

namespace zima::cam::brake {
struct Solid {
    std::string id;
    TopoDS_Shape shape;
};
// Single-piece prototype tools. Keep existing stations on their original
// profiles, including the shallow 78 degree offset.
enum class DeepPunch { None, H163, H250 };
struct Tooling {
    // All coordinates refer to the open die surface or the punch tip plane.
    // Fixtures are loaded as full solids, with no axial extrusion assumption.
    std::vector<Solid> ram,bed;
    // Optional full work tools in the same machine coordinates. Verify the
    // working profile before treating any portion as a permitted contact.
    std::optional<Solid> punch,die;
    double height_mm{60.},die_half_width_mm{20.},included_rad{1.3962634015954636};
    // Limit only the shank. The legacy tool has uninterrupted flanks.
    bool slim_punch{},die78{};
    PunchLayout layout;
    std::vector<std::string> segment_ids;
    std::optional<BackgaugeSpec> backgauge;
    bool gooseneck{}; // single piece, throat on the +X side
    DeepPunch deep{DeepPunch::None};
};
struct Geometry {
    std::vector<Solid> sheet,ram,bed;
};
[[nodiscard]] Geometry geometry(const Strip&,const Setup&,const Tooling&,const Placement&);
// Gauge-equipped machines use front loading along +X and removal along
// -X. Only tooling-only studies use -Z. Reorientation outside the envelope
// assumes free space. No transfer or grip model is inferred.
struct ToolMeshes {
    kernel::ViewerMesh ram,bed,frame;
    // Exact axial limit of the tooling in machine coordinates.
    double minimum_z{};
};
[[nodiscard]] ToolMeshes preview_tooling(const Strip&,const Setup&,const Tooling&);
struct Limits {
    double gap_mm{.05};
    double tolerance_mm{1.e-6};
    unsigned subdivisions{14};
    std::function<bool()> stop;
    bool allow_tilt{true};
    bool allow_shift{true};
};
[[nodiscard]] Trial verify_stroke(const Strip&,const std::vector<double>& before,
    const Operation&,const Setup&,const Tooling&,const Limits&,bool forward);
}
