#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <atomic>

namespace zima::workspace {
// Retain the published occurrence results. No mate, cut or source update.
struct CollisionInput {
    struct Member {
        std::string path;
        kernel::BodySnapshot source;
        std::vector<assembly::ComponentPlacement> frames;
    };
    std::vector<Member> members;
    std::vector<std::string> unavailable;
};
struct CollisionReport {
    struct Pair { std::string first, second; double volume_mm3; };
    std::vector<Pair> overlaps;
    std::vector<std::string> unavailable;
    std::size_t objects{}, candidates{};
};
enum class CollisionPaths { Labels, InstanceIds };
[[nodiscard]] CollisionInput collision_input(const assembly::AssemblyDocument&,
                                              CollisionPaths paths=CollisionPaths::Labels);
[[nodiscard]] CollisionReport check_collisions(const CollisionInput&,const std::atomic_bool& stop);
}
