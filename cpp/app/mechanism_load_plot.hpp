#pragma once
#include "mechanism_samples.hpp"
#include "rotor_fem_response.hpp"
#include <zima/mechanisms/load_history.hpp>
#include <QStringList>

namespace zima::app {

struct MechanismLoadPlot {
    enum Output { Input, InwardForce, ShaftTorque, Volume, Stress, Displacement, Reaction };
    analysis::LoadHistory history;
    Output output;
    const RotorFemResponse* response{};

    static std::optional<analysis::LoadHistory> parse(const QString& text, analysis::LoadAxis axis,
                                                      analysis::LoadQuantity quantity, bool repeat) {
        std::vector<analysis::LoadKnot> knots;
        for (const auto& pair : text.split(';')) {
            const auto fields = pair.split('=');
            if (fields.size() != 2) return {};
            bool xOk{}, yOk{};
            const auto x = fields[0].trimmed().replace(',', '.').toDouble(&xOk);
            const auto y = fields[1].trimmed().replace(',', '.').toDouble(&yOk);
            if (!xOk || !yOk || std::abs(x) > 1.e100 || std::abs(y) > 1.e100) return {};
            knots.push_back({x,y});
        }
        return analysis::LoadHistory::create(axis,quantity,std::move(knots),repeat);
    }

    std::optional<double> evaluate(double seconds, std::optional<double> radians) const {
        const auto input = history.evaluate(seconds,radians ? std::optional(*radians*180./std::numbers::pi) : std::nullopt);
        if (!input || output == Input) return input;
        if (!radians || history.quantity()!=analysis::LoadQuantity::PressureMPa) return {};
        if(output>=Stress) {
            if(!response)return {};
            if(output==Stress)return response->peak_stress(*input);
            if(output==Displacement)return response->peak_displacement_um(*input);
            return response->signed_reaction(*input);
        }
        const auto state = mechanisms::WankelChamber::evaluate(*radians,*input);
        if (output == InwardForce) return state.inward_force_n;
        if (output == ShaftTorque) return state.torque_nm;
        return state.volume_cm3;
    }

    // Merge every crossed history knot into the player's time grid, including
    // reverse runs and repeated cycles. A narrow input pulse must not disappear
    // between two regular samples. Refuse unbounded plot density explicitly.
    bool sample(const MechanismSamples& data, std::vector<double>& times, std::vector<double>& values) const {
        constexpr std::size_t maximum = 50000;
        const auto* angles = data.drive_channel ? &data.channels.at(*data.drive_channel).values : nullptr;
        const bool angular = history.axis()==analysis::LoadAxis::Degrees;
        if ((angular || output!=Input) && !angles) return false;
        const auto count = data.channels.front().values.size();
        if (count < 2 || data.duration<=0.) return false;
        std::optional<double> previous_pressure;
        const auto append = [&](double t,double angle) {
            const auto value = evaluate(t,angle);
            if (times.size()>=maximum || !value || !std::isfinite(*value)) return false;
            // A sign change is a sharp minimum for either unsigned FEM peak.
            if(output==Stress||output==Displacement) {
                const auto p=history.evaluate(t,angle*180./std::numbers::pi);
                if(!p)return false;
                if(previous_pressure&&((*p<0.&&*previous_pressure>0.)||(*p>0.&&*previous_pressure<0.))) {
                    if(times.size()+1>=maximum)return false;
                    times.push_back(std::lerp(times.back(),t,*previous_pressure/(*previous_pressure-*p)));
                    values.push_back(0.);
                }
                previous_pressure=*p;
            }
            times.push_back(t);
            values.push_back(*value);
            return true;
        };
        std::vector<double> fractions;
        const auto period = history.period();
        const auto& knots = history.knots();
        double t0=0., a0=angles ? angles->front().x : 0.;
        if (!append(t0,a0)) return false;
        for (std::size_t i=1;i<count;++i) {
            const double t1=data.duration*(double(i)/(count-1)), a1=angles ? angles->at(i).x : 0.;
            const double x0=angular ? a0*180./std::numbers::pi : t0;
            const double x1=angular ? a1*180./std::numbers::pi : t1;
            const auto [lo,hi]=std::minmax(x0,x1);
            fractions.clear();
            if (!std::isfinite(hi-lo)) return false;
            if (hi>lo) {
                for (const auto& knot:knots) {
                    double x=knot.position;
                    if (period) {
                        if (x==knots.back().position) break;
                        x=std::fma(std::floor((lo-x)/period),period,x);
                        if (!std::isfinite(x)) return false;
                        if (x<=lo) x+=period;
                        if (x<=lo) return false;
                    } else if (x<=lo) continue;
                    while (x<hi) {
                        if (fractions.size()>=maximum) return false;
                        fractions.push_back((x-x0)/(x1-x0));
                        if (!period) break;
                        if (x+period<=x) return false;
                        x+=period;
                    }
                }
            }
            if (output==ShaftTorque || output==Volume) {
                const auto steps=std::ceil(std::abs(a1-a0)*90./std::numbers::pi);
                if (steps>maximum) return false;
                for (int j=1;j<steps;++j) fractions.push_back(j/steps);
            }
            std::ranges::sort(fractions);
            for (double f:fractions)
                if (!append(std::lerp(t0,t1,f),std::lerp(a0,a1,f))) return false;
            if (!append(t1,a1)) return false;
            t0=t1;
            a0=a1;
        }
        return true;
    }
};
}
