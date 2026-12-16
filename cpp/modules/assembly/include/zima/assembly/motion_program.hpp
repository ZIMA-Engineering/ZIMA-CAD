#pragma once
#include <zima/assembly/spatial_motion.hpp>
#include <memory>

namespace zima::assembly {
// Borrows one prepared spatial solver and its immutable source. All poses
// are transient. Timing is in seconds from the first accepted program frame.
class MotionProgramPlayer {
public:
    MotionProgramPlayer(const AssemblySession&,PreparedSpatialMotion&,const MechanismProgram&);
    ~MotionProgramPlayer();
    MotionProgramPlayer(const MotionProgramPlayer&)=delete;
    MotionProgramPlayer& operator=(const MotionProgramPlayer&)=delete;
    bool advance(double seconds);
    [[nodiscard]] bool finished() const;
    [[nodiscard]] std::size_t step() const;
    [[nodiscard]] double duration() const;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
