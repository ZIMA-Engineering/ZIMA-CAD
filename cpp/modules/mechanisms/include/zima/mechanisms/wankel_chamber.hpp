#pragma once
#include <cmath>
#include <numbers>

namespace zima::mechanisms {

// Analytical section of the two published Wankel examples. Opt-in reference
// dimensions, not a reconstruction of user solids or a combustion model.
struct WankelChamber {
    static constexpr double radius = 105., eccentricity = 15., width = 80., rise = 21.; // mm
    static constexpr double chord = std::numbers::sqrt3 * radius;
    static constexpr double flank_radius = (chord * chord / 4. + rise * rise) / (2. * rise);
    static constexpr double center_offset = flank_radius - rise - radius / 2.;
    static constexpr double pi = std::numbers::pi;

    struct Result {
        double volume_cm3, inward_force_n, torque_nm;
    };

    // Track the flank between the first two tips. Pressure is uniform and
    // relative to the equal pressure on the other two flanks. The projected
    // area is chord times axial width. The resultant passes through the journal.
    static Result evaluate(double shaft_rad, double pressure_mpa) {
        static const double arc = 2. * std::asin(chord / (2. * flank_radius));
        // Green's theorem on the epitrochoid minus the circular rotor segment.
        static const double mean_area = (radius * radius + 3. * eccentricity * eccentricity) * pi / 3.
            - .5 * radius * radius * std::sin(2. * pi / 3.)
            - .5 * flank_radius * flank_radius * (arc - std::sin(arc));
        const double phase = 2. * shaft_rad / 3. - pi / 3.;
        const double area = mean_area - 1.5 * eccentricity * chord * std::cos(phase);
        const double force = chord * width * pressure_mpa;
        return {area * width / 1000., force, force * eccentricity * std::sin(phase) / 1000.};
    }
};
}
