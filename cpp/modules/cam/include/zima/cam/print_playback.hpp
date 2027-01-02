#pragma once
#include <zima/cam/program.hpp>
#include <cstddef>
#include <span>

namespace zima::cam::printing {

// Transient offline data only. Coordinates are absolute in the plate frame.
// The planner owns the flow model. Playback never derives extrusion from
// the length of a travel move or reinterprets an extruder counter.
enum class Role { Travel, Wall, Fill, Bridge, Support, Interface };
struct Move {
    Point end;
    Role role{Role::Travel};
    double feed_mm_min{};
    double width_mm{}, volume_mm3{};
};
struct Layer {
    double top_mm{};
    std::vector<Move> moves;
};
struct Deposit {
    double part_mm3{}, support_mm3{};
};
// Two instanced vec4 attributes. Positions stay local to the bed. The
// renderer owns the buffer, so the timeline retains no second mesh or VBO.
struct RoadInstance {
    // Subtract in double precision before packing. At the far bed edge,
    // two distinct endpoints can round to the same float.
    float x0,y0,dx,dy;
    float top,height,width,role;
};
static_assert(sizeof(RoadInstance)==32);
struct DrawPrefix {
    std::size_t count{};
    double last_fraction{1.};
};
struct Sample {
    Point tip;
    std::size_t layer{}, move{}; // Zero-based layer and global move indices.
    double fraction{};
    Deposit deposited;
    DrawPrefix draw;
};

struct Segment {
    Move move;
    std::size_t layer{};
    double end_seconds{};
    Deposit total;
    std::size_t roads{};
};

// Ordered, constant-feed linear moves. A seek is independent of every
// earlier seek. The visible prefix ends partway through sample.move.
class Timeline {
public:
    Timeline(Point plate_size, Point initial_tip, std::span<const Layer> layers);
    [[nodiscard]] double duration() const { return steps_.back().end_seconds; }
    [[nodiscard]] double layer_start(std::size_t layer) const;
    // Intersect a seek with a horizontal cut at the top of a layer. No
    // per-instance test or clipping of later geometry is needed on the GPU.
    [[nodiscard]] DrawPrefix through_layer(DrawPrefix draw, std::size_t layer) const;
    [[nodiscard]] std::span<const Segment> segments() const { return steps_; }
    [[nodiscard]] std::size_t road_count() const { return steps_.back().roads; }
    void write_instances(std::span<RoadInstance> destination) const;
    [[nodiscard]] Sample at(double seconds) const;
private:
    Point initial_;
    std::vector<Segment> steps_;
    struct LayerIndex { std::size_t first; double base_mm; };
    std::vector<LayerIndex> layers_;
};

// Test rig with zero tool offset, stationary nozzle Y and a sliding bed.
struct RigPose { Point tip, plate_origin; };
[[nodiscard]] RigPose zc_print_01_pose(Point plate_tip, double fixed_nozzle_y);

} // namespace zima::cam::printing
