#pragma once
#include <zima/workspace/family_operations.hpp>

namespace zima::workspace::legacy_fasteners {
// A missing factory occurrence keeps the original document ID and logical path.
// Never publish a reconstructed Part into an installation or a project.
bool resolve(assembly::PartOccurrence&);
struct Source {
    document::PartDocument part;
    std::vector<kernel::BodyResult> bodies;
};
std::shared_ptr<const Source> recover(const std::filesystem::path&, const std::string& expected);
}
