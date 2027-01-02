#pragma once

#include <zima/assembly/assembly_document.hpp>
#include <zima/kernel/rigid_transform.hpp>
#include <memory>
#include <span>
#include <stop_token>

namespace zima::assembly {

// A path selects a specific instance, even when two machines share an ASMZ.
// Each mechanism is solved by its immediate owner in its own coordinates.
struct MachinePoint {
    std::vector<std::string> path;
    std::string point;
};
struct MachineDrive {
    std::vector<std::string> path;
    std::string mechanism;
    kernel::Vec3 gain;
    double offset{};
};
struct MachineSetup {
    MachinePoint tool,work;
    std::vector<MachineDrive> drives;
};
struct MachineMember {
    kernel::BodySnapshot geometry;
    kernel::RigidTransform pose;
    std::string color;
};

// Immutable source snapshots and private solver poses. No source tab, mate
// calculation, geometry evaluation or file access during playback.
class MachineMotion {
public:
    using Sources=std::map<std::string,AssemblyDocument>;
    MachineMotion(AssemblyDocument root,Sources children,const MachineSetup&);
    static std::unique_ptr<MachineMotion> load(const std::filesystem::path&,const MachineSetup&,
        std::stop_token stop={});
    ~MachineMotion();
    bool move(kernel::Vec3 demand,double tolerance=1.e-6);
    [[nodiscard]] kernel::RigidTransform tool()const;
    [[nodiscard]] kernel::RigidTransform work()const;
    [[nodiscard]] kernel::RigidTransform relative()const;
    [[nodiscard]] std::span<const MachineMember> members()const;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
