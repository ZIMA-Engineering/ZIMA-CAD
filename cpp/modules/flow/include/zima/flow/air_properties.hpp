#pragma once
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zima::flow {

// Dry, calorically perfect air. Static temperature and absolute pressure.
// The reference gas constant reproduces the standard sea-level density.
struct Air {
    double temperature_K,pressure_Pa;
    static constexpr double R=101325./(1.225*288.15);
    static Air measured(double temperature_C,double pressure_Pa) {
        const double kelvin=temperature_C+273.15;
        if(!(kelvin>0.&&pressure_Pa>0.&&std::isfinite(kelvin)&&std::isfinite(pressure_Pa)))
            throw std::invalid_argument("Invalid air state");
        return {kelvin,pressure_Pa};
    }
    // US Standard Atmosphere 1976, first two geopotential layers.
    static Air standard(double height_m) {
        if(!(height_m>=0.&&height_m<=20000.))throw std::invalid_argument("Invalid geopotential height");
        constexpr double lapse=.0065,g=9.80665;
        const double t=288.15-lapse*std::min(height_m,11000.);
        const double p=101325.*std::pow(t/288.15,g/(R*lapse));
        return {t,p*std::exp(-g*std::max(0.,height_m-11000.)/(R*t))};
    }
    double density() const {return pressure_Pa/(R*temperature_K);}
    double sound_speed() const {return std::sqrt(1.4*R*temperature_K);}
    double viscosity() const {return 1.458e-6*std::pow(temperature_K,1.5)/(temperature_K+110.4);}
    double reynolds(double speed,double chord_m) const {return density()*speed*chord_m/viscosity();}
    double dynamic_pressure(double speed) const {return .5*density()*speed*speed;}
    // Adiabatic inviscid outer stream only, not the wall temperature.
    double static_C(double speed,double local_speed) const {
        return (temperature_K-273.15)+(speed*speed-local_speed*local_speed)/(7.*R);
    }
    double stagnation_C(double speed) const {return static_C(speed,0.);}
    bool low_speed(double speed) const {return std::abs(speed)<=std::min(100.,.3*sound_speed());}
};
} // namespace zima::flow
