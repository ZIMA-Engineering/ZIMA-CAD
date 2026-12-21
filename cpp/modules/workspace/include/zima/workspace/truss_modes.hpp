#pragma once
#include <zima/workspace/sketch_truss.hpp>

namespace zima::workspace::truss {
struct NaturalMode {
    double frequency_Hz{},relative_residual{};
    // Mass-normalized vectors on the analysis mesh. Scale only for presentation.
    std::vector<Vector> translation,rotation;
};
struct ModeSet {
    Mesh mesh;
    double mass_kg{},density_kg_m3{};
    std::vector<NaturalMode> modes;
};
// Undamped, unstressed, uniformly dense members. The original joints occupy
// the first mesh nodes. Extra stations and independent pin rotations are local.
ModeSet natural_modes(const Mesh&,const Definition&,double density_kg_m3,
                      unsigned requested=6,unsigned frame_subdivisions=6,double maximum_angle_deg=2.5);
} // namespace zima::workspace::truss
