#include <zima/cam/print_playback.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace zima::cam::printing {
namespace {
bool positive(double value) { return std::isfinite(value) && value > 0.; }
bool inside(Point p, Point limit, double margin = 0.) {
    return p.x >= margin && p.x <= limit.x - margin &&
           p.y >= margin && p.y <= limit.y - margin && p.z >= 0. && p.z <= limit.z;
}
}

Timeline::Timeline(Point size, Point start, std::span<const Layer> layers) : initial_(start) {
    if (!positive(size.x) || !positive(size.y) || !positive(size.z) ||
        !inside(start, size) || layers.empty())
        throw std::invalid_argument("Invalid print envelope or initial position");
    layers_.reserve(layers.size());
    steps_.reserve(std::accumulate(layers.begin(), layers.end(), std::size_t{},
        [](auto count, const Layer& layer){ return count + layer.moves.size(); }));
    double seconds = 0., previous_z = 0.;
    std::size_t roads = 0;
    Deposit total;
    for (const auto& layer : layers) {
        if (!(layer.top_mm > previous_z && layer.top_mm <= size.z) || layer.moves.empty())
            throw std::invalid_argument("Invalid print layer");
        layers_.push_back({steps_.size(), previous_z});
        previous_z = layer.top_mm;
        for (const auto& move : layer.moves) {
            const auto end = move.end;
            if (!positive(move.feed_mm_min) || !inside(end, size))
                throw std::invalid_argument("Invalid print motion");
            if (move.role == Role::Travel) {
                if (move.volume_mm3 != 0. || move.width_mm != 0.)
                    throw std::invalid_argument("Travel cannot deposit material");
            } else {
                const double margin = move.width_mm / 2.;
                if (!positive(move.volume_mm3) || !positive(move.width_mm) ||
                    start.z != layer.top_mm || end.z != layer.top_mm ||
                    !inside(start,size,margin) || !inside(end,size,margin))
                    throw std::invalid_argument("Invalid planar print road");
                switch (move.role) {
                case Role::Wall: case Role::Fill: case Role::Bridge:
                    total.part_mm3 += move.volume_mm3;
                    break;
                case Role::Support: case Role::Interface:
                    total.support_mm3 += move.volume_mm3;
                    break;
                default: throw std::invalid_argument("Unknown print role");
                }
                ++roads;
            }
            const double length = std::hypot(end.x-start.x,end.y-start.y,end.z-start.z);
            const double next = seconds + length * 60. / move.feed_mm_min;
            if (!(next > seconds) || !std::isfinite(next) ||
                !std::isfinite(total.part_mm3 + total.support_mm3))
                throw std::invalid_argument("Invalid print time or volume");
            steps_.push_back({move, layers_.size()-1, next, total, roads});
            seconds = next;
            start = end;
        }
    }
}

void Timeline::write_instances(std::span<RoadInstance> destination) const {
    if (destination.size() != road_count()) throw std::invalid_argument("Wrong print buffer size");
    const auto pack = [](double value) {
        if (std::abs(value) > std::numeric_limits<float>::max()) throw std::overflow_error("Print coordinate range");
        return static_cast<float>(value);
    };
    auto from = initial_;
    for (const auto& step : steps_) {
        const auto& m = step.move;
        if (m.role != Role::Travel) {
            const auto base = layers_[step.layer].base_mm;
            auto& out = destination[step.roads-1];
            out = {pack(from.x),pack(from.y),pack(m.end.x-from.x),pack(m.end.y-from.y),
                   pack(m.end.z),pack(m.end.z-base),pack(m.width_mm),static_cast<float>(m.role)};
            if ((out.dx==0 && out.dy==0) || !out.height || !out.width)
                throw std::overflow_error("Print road below display resolution");
        }
        from = m.end;
    }
}

double Timeline::layer_start(std::size_t layer) const {
    const auto index = layers_.at(layer).first;
    return index ? steps_[index-1].end_seconds : 0.;
}

DrawPrefix Timeline::through_layer(DrawPrefix draw, std::size_t layer) const {
    if (layer >= layers_.size()) throw std::out_of_range("Unknown print layer");
    const auto end = layer+1 == layers_.size() ? road_count() : steps_[layers_[layer+1].first-1].roads;
    return draw.count <= end ? draw : DrawPrefix{end,1.};
}

Sample Timeline::at(double seconds) const {
    if (!std::isfinite(seconds)) throw std::invalid_argument("Invalid print playback time");
    seconds = std::clamp(seconds, 0., duration());
    // At a shared endpoint the next segment starts at fraction zero.
    auto it = std::upper_bound(steps_.begin(), steps_.end(), seconds,
        [](double t, const Segment& step){ return t < step.end_seconds; });
    if (it == steps_.end()) --it;
    const auto index = static_cast<std::size_t>(it - steps_.begin());
    const auto* prev = index ? &steps_[index-1] : nullptr;
    const auto from = prev ? prev->move.end : initial_;
    const auto to = it->move.end;
    const auto t0 = prev ? prev->end_seconds : 0.;
    const auto d0 = prev ? prev->total : Deposit{};
    const auto f = (seconds-t0)/(it->end_seconds-t0);
    // At a travel or exact boundary the previous road stays complete.
    const auto draw = it->move.role != Role::Travel && f>0.
        ? DrawPrefix{it->roads,f} : DrawPrefix{prev ? prev->roads : 0,1.};
    return {{std::lerp(from.x,to.x,f),std::lerp(from.y,to.y,f),std::lerp(from.z,to.z,f)},
            it->layer, index, f, {std::lerp(d0.part_mm3,it->total.part_mm3,f),
                                  std::lerp(d0.support_mm3,it->total.support_mm3,f)},draw};
}

RigPose zc_print_01_pose(Point p, double fixed_nozzle_y) {
    return {{p.x,fixed_nozzle_y,p.z},{0.,fixed_nozzle_y-p.y,0.}};
}
} // namespace zima::cam::printing
