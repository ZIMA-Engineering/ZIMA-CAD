#pragma once
#include <zima/kernel/occt_kernel.hpp>
#include <set>

namespace zima::kernel {
// Returns a new self-contained archive. Face keys belong to this immutable input.
[[nodiscard]] FrozenStepComponent remove_imported_faces(
    const StepRequest&, const std::set<std::string>& keys);
}
