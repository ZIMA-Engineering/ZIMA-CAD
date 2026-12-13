#pragma once
#include <string>

namespace zima::assembly {
class AssemblyDocument;

// A private edit candidate only. An ordinary overconstrained part must never
// acquire new freedoms. A second solution is selected explicitly by the editor.
enum class ClosureResult { NotApplicable, Single, Two };
[[nodiscard]] ClosureResult close_planar_four_bar(
    AssemblyDocument& candidate, const std::string& occurrence, bool other = false);
}
