#pragma once
#include <cstddef>
#include <mutex>

namespace zima::kernel {

// One mailbox per import. The worker publishes completed units for the
// current phase. A zero total means that this phase has no known denominator.
// Reading a snapshot never calls the UI or touches the private model.
class StepImportProgress final {
public:
    enum class Phase { Reading, Transfer, Structure, Geometry, Parts, Bodies,
                       Evaluating, Hierarchy, Preparing, Writing, Publishing };
    struct Snapshot {
        Phase phase{Phase::Reading};
        std::size_t done{}, total{};
        bool operator==(const Snapshot&) const = default;
    };
    void publish(Phase phase, std::size_t done=0, std::size_t total=0) {
        std::lock_guard lock(mutex_);
        current_={phase,done,total};
    }
    [[nodiscard]] Snapshot snapshot() const {
        std::lock_guard lock(mutex_);
        return current_;
    }
private:
    mutable std::mutex mutex_;
    Snapshot current_;
};

} // namespace zima::kernel
