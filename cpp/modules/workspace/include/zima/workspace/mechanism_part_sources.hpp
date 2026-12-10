#pragma once
#include <zima/workspace/workspace.hpp>

namespace zima::workspace {
// Command-owned immutable native source snapshots. Open unsaved Parts and
// evaluated Family members are authoritative; already hydrated sources are
// shared without reopening their files. No material calculation occurs here.
class MechanismPartSources {
public:
    explicit MechanismPartSources(const Workspace& live):live_(&live){}
    const document::DocumentSession& get(const assembly::PartOccurrence&);
    // Pointer-frame checks perform no filesystem work. The command's idle
    // timer can additionally invalidate a closed source edited on disk.
    [[nodiscard]] bool current(bool check_files=false) const;
private:
    struct Entry {
        std::string id,root;
        std::filesystem::path path;
        std::shared_ptr<const int> identity;
        std::uint64_t generation{};
        std::filesystem::file_time_type modified{};
        std::uintmax_t size{};
        std::unique_ptr<document::DocumentSession> snapshot;
    };
    const Workspace* live_;
    std::vector<Entry> sources_;
};
}
