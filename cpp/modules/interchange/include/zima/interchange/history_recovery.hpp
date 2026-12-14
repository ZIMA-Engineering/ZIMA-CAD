#pragma once
#include <string>
#include <vector>

namespace zima::interchange {
// Transient import diagnostics. The resulting document only owns native data.
struct HistoryRecovery {
    std::size_t features{}, sketches{}, relations{};
    std::vector<std::string> skipped;
    bool inferred{};
};
}
