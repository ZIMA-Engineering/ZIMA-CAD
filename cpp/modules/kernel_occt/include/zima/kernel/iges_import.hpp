#pragma once

#include <zima/kernel/occt_kernel.hpp>

namespace zima::kernel {
// Capture the exact native input to history evaluation. The ordinary kernel
// import API additionally returns a ready-to-display, measured BodyResult.
[[nodiscard]] FrozenStepComponent freeze_iges_component(
    const std::string& path, const std::string& owner_id, double mesh_deflection);
}
