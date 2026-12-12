#pragma once

#include <zima/workspace/model_calculation.hpp>

namespace zima::workspace {

// Ordered preparation has already settled preceding owners. Keep them as
// read-only reference sources while refreshing only this consumer's Sketches.
bool refresh_owned_sketch_external_references(
    document::PartDocument& document,
    const std::vector<kernel::BodyResult>& calculated_boundaries,
    const kernel::OcctKernel& kernel, const std::string& owner);

}
