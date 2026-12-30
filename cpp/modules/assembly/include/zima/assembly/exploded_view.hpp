#pragma once
#include <zima/kernel/rigid_transform.hpp>
#include <map>
#include <string>
#include <vector>

namespace zima::assembly {

class AssemblyDocument;

// Presentation only. All references are IDs in the immediate owning Assembly.
// Motion is relative to the preceding state in the owning frame. Store turns
// (including whole revolutions) rather than interpolating endpoint rotations.
struct ExplosionStep {
    std::string id, name;
    std::vector<std::string> group;
    kernel::Vec3 axis{0,0,1}, pivot{};
    double travel{}, turns{}, seconds{1};
    bool locked{};
    std::map<std::string,bool> visibility;
    bool operator==(const ExplosionStep&) const = default;
};
struct ExplodedView {
    std::string id, name, base;
    std::vector<ExplosionStep> steps;
    bool operator==(const ExplodedView&) const = default;
};
struct ExplosionState {
    std::vector<kernel::RigidTransform> poses;
    std::vector<bool> visible;
};
class ExplosionPlayer {
public:
    ExplosionPlayer(const AssemblyDocument&,const ExplodedView&);
    // 0 = assembled, 1 = end of the first step, etc. Absolute sampling
    // avoids drift and reconstructs the same state on reverse or seek.
    ExplosionState sample(double position) const;
private:
    struct Clip {
        kernel::Vec3 axis, pivot;
        double travel, turns;
        std::vector<std::size_t> members;
        std::map<std::size_t,bool> visibility;
    };
    ExplosionState initial_;
    std::vector<Clip> clips_;
};

std::string store_explosions(const std::vector<ExplodedView>&);
std::vector<ExplodedView> read_explosions(const std::string&);
AssemblyDocument exploded_display(const AssemblyDocument&,const std::string& id,
    const std::string& step={},bool before=false);
ExplodedView suggest_explosion(const AssemblyDocument&,const std::map<std::string,std::string>& types,
    const ExplodedView& seed);

} // namespace zima::assembly
