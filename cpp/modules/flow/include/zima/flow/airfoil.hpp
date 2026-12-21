#pragma once
#include <array>
#include <vector>

namespace zima::flow {

// Single, sharp-tailed section in the local sketch XY plane. Coordinates
// run from nose to tail and are normalized by the chord along X.
struct Station {
    double x{}, upper{}, lower{};
};
struct Airfoil {
    double chord_m{};
    std::vector<Station> stations;
    double height(double x, bool upper) const;
    // Location before normalization in the source Sketch or section frame.
    std::array<double,2> leading_edge_mm{};
};

struct Velocity {
    double x{}, y{};
    double speed() const;
    double cp() const { return 1.-x*x-y*y; }
};
struct Basis {
    Velocity along, across;
    Velocity at(Velocity wind) const;
};
// Endpoints relative to the leading edge, in metres in section XY.
// Positive gauge pressure acts inward. Forces and moments are per metre
// of span. The moment is positive counterclockwise about the leading edge.
struct SkinLoad {
    double x0,y0,x1,y1;
    double pressure_pa,fx_n_m,fy_n_m,mz_nm_m;
};
struct AirfoilResult {
    Velocity wind;
    double cl{}, circulation_cl{}, normal_residual{};
    // Signed velocities along the CCW contour, from the upper trailing edge.
    std::vector<double> tangential;
    double lift_per_m(double density, double speed, double chord_m) const;
    std::vector<SkinLoad> skin_loads(double density,double speed) const;
private:
    friend class PanelFlow;
    std::vector<std::array<double,2>> outline_m;
};

// Vortex sheet with linearly varying strength on each panel. Solve once
// for two unit streams. All velocities are relative to the free stream.
class PanelFlow {
public:
    explicit PanelFlow(Airfoil);
    const Airfoil& profile() const { return profile_; }
    AirfoilResult solve(double degrees) const;
    Basis exterior(double x, double y) const; // off the surface, in chord units
private:
    struct Panel {
        Velocity start, tangent, normal, center;
        double length;
        std::array<Velocity,2> vortices(Velocity p,bool self=false) const;
    };
    Airfoil profile_;
    std::vector<Panel> panels_;
    std::vector<Velocity> strengths_;
    std::vector<Basis> surface_;
};
} // namespace zima::flow
