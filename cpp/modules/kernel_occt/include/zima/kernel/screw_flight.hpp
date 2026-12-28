#pragma once
#include <zima/kernel/occt_kernel.hpp>

namespace zima::kernel {
// Diameters describe the two edges of the formed mid-surface. All sizes in mm.
struct ScrewFlight {
    double bore{85}, diameter{450}, pitch{300}, thickness{3}, sweep{360};
    bool left{};
    enum class Cut { Automatic, Angle, Slit } cut{Cut::Automatic};
    double gap{0}, kerf{0.2}, bore_correction{}, diameter_correction{};
};

struct FlightBlank {
    double inside{}, outside{}, gap_degrees{}, theoretical_gap{}, inner_length{}, outer_length{};
    double inner_half_angle{}, outer_half_angle{}; // radians at the physical cut edges
    bool slit{};
};

[[nodiscard]] FlightBlank develop_flight(const ScrewFlight&);
[[nodiscard]] FrozenStepComponent form_flight(const ScrewFlight&);
} // namespace zima::kernel
