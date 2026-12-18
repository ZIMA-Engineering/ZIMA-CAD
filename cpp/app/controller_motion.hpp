#pragma once
#include "controller_preferences.hpp"
#include <QByteArray>
#include <QSet>
#include <functional>

namespace zima::app::controller {
using Axes=std::array<double,6>;
struct Motion {
    double pan_x{},pan_y{},zoom{}; // View-height fractions, and logarithmic zoom in.
    std::array<double,3> rotation{}; // Camera-space rotation vector in degrees.
    [[nodiscard]] bool empty()const {
        return pan_x==0&&pan_y==0&&zoom==0&&rotation==std::array<double,3>{};
    }
};
inline double response(double input,double dead_zone) {
    if(!std::isfinite(input))return 0;
    const auto magnitude=std::clamp(std::abs(input),0.,1.);
    if(magnitude<=dead_zone)return 0;
    return std::copysign((magnitude-dead_zone)/(1-dead_zone),input);
}
// Kept independent from widgets/transports so stale input, impulses and timing
// can be verified without a connected device or a geometry calculation.
class MotionState {
public:
    Axes axes{};
    std::array<qint64,6> received{-1,-1,-1,-1,-1,-1};
    QSet<int> held;
    double zoom_impulse{};
    qint64 impulse_received{-1};
    void clear_motion(){axes={};received.fill(-1);zoom_impulse=0;impulse_received=-1;}
    void clear(){clear_motion();held.clear();}
    void update(const Axes& values,unsigned mask,qint64 now) {
        for(int i=0;i<6;++i)if(mask&(1u<<i)) {
            axes[i]=std::isfinite(values[i])?std::clamp(values[i],-1.,1.):0;received[i]=now;
        }
    }
    [[nodiscard]] QSet<int> buttons(const QSet<int>& next) {
        auto pressed=next-held;held=next;return pressed;
    }
    [[nodiscard]] double input(int source,qint64 now)const {
        if(source<0||source>=6||received[source]<0||now<received[source]||now-received[source]>150)return 0;
        return axes[source];
    }
    [[nodiscard]] Motion advance(const Profile& profile,double seconds,qint64 now) {
        Motion result;
        if(!std::isfinite(seconds)||seconds<=0||seconds>.1) {clear_motion();return result;}
        // A legacy NaviGo Z step already represents an integrated logarithmic
        // zoom. Convert it back to axis travel so it follows Z if reassigned.
        constexpr double zoom_rate=1.5;
        const double z_step=impulse_received>=0&&now>=impulse_received&&now-impulse_received<=150
            ?zoom_impulse/zoom_rate:0.;
        zoom_impulse=0;impulse_received=-1;
        const auto travel=[&](int row) {
            const int source=profile.sources[row];
            const double value=response(input(source,now),profile.dead_zone)*seconds+(source==2?z_step:0.);
            return profile.inverted[row]?-value:value;
        };
        result.pan_x=travel(0)*profile.pan_speed;
        result.pan_y=travel(1)*profile.pan_speed;
        result.zoom=travel(2)*zoom_rate*profile.zoom_speed;
        if(profile.rotation)for(int i=0;i<3;++i)
            result.rotation[i]=travel(i+3)*90*profile.rotation_speed;
        return result;
    }
};
class NaviGoParser {
public:
    // Independent implementation of the documented newline CSV protocol.
    // Preserve every Z impulse, including when a later idle line is in the
    // same serial chunk. Status/invalid lines never overwrite valid motion.
    void feed(const QByteArray& bytes,const std::function<void(const Axes&)>& frame) {
        for(char byte:bytes) {
            if(byte=='\n') {
                if(!discarding_)parse(frame);
                pending_.clear();discarding_=false;
            } else if(!discarding_) {
                if(pending_.size()>=256){pending_.clear();discarding_=true;}
                else pending_.append(byte);
            }
        }
    }
    void clear(){pending_.clear();discarding_=false;}
private:
    QByteArray pending_;bool discarding_{};
    void parse(const std::function<void(const Axes&)>& frame) {
        const auto fields=pending_.trimmed().split(',');if(fields.size()!=6)return;
        Axes values{};
        for(int i=0;i<6;++i) {
            bool ok=false;values[i]=fields[i].trimmed().toDouble(&ok);
            if(!ok||!std::isfinite(values[i])||std::abs(values[i])>1000000)return;
        }
        frame(values);
    }
};
} // namespace zima::app::controller
