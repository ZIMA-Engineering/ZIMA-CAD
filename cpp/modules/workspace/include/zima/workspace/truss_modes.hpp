#pragma once
#include <functional>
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

// The retained stiffness factor evaluates the static contribution of all
// omitted modes on the identical analysis mesh, including released ends.
struct HarmonicBasis : ModeSet {
    std::size_t joints{};
    double limit_Hz{};
    std::function<FrameResult(std::span<const Vector>)> flexibility;
};
HarmonicBasis harmonic_basis(const Mesh&,const Definition&,double density_kg_m3);

struct HarmonicField {
    // u(t) = cosine cos(wt) + sine sin(wt) for F cos(wt).
    FrameResult cosine,sine;
    double peak_mm{}; // largest resultant amplitude among authored joints
};
double harmonic_amplitude(Point cosine,Point sine);
struct FrequencySample {double Hz,mm;};
struct FrequencySweep {
    std::vector<FrequencySample> samples;
    FrequencySample maximum{};
};
// Reproject only when the spatial distribution of forces changes.
// The basis must outlive the load. Damping is a fraction of critical.
class HarmonicLoad {
    const HarmonicBasis& basis_;
    FrameResult equilibrium_;
    std::vector<double> contributions_;
    void evaluate(double Hz,double damping,HarmonicField&,bool full)const;
public:
    HarmonicLoad(const HarmonicBasis&,std::span<const Vector> forces_N);
    HarmonicField at(double Hz,double damping)const;
    FrequencySweep sweep(double damping)const;
};
} // namespace zima::workspace::truss
