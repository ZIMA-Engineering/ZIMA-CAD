#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <array>
#include <optional>
#include <string>

namespace zima::assembly {

struct WeldFace {
    std::string occurrence,document,owner,key;
    bool operator==(const WeldFace&) const = default;
};

struct WeldDefinition {
    enum class Kind { Fillet, Butt };
    Kind kind{Kind::Fillet};
    std::array<WeldFace,2> faces;
    std::string material;
    double density_kg_m3{};
    double size{4}; // Effective throat for fillet, fill depth for square butt.
    double crown{}; // Sagitta of the exposed circular arc. Zero is flat.
    bool reverse{};
    bool opposite{}; // Start a butt fill from the other rim.
    bool full{true};
    double offset{},length{40},pitch{70};
    unsigned count{1};
    bool operator==(const WeldDefinition&) const = default;
};

// Unit vectors in the immediate owning Assembly. Keep a last valid frame for
// repair. A failed operation never contributes its previous solid to totals.
struct WeldRoute {
    kernel::Vec3 start,tangent,first,second;
    double span{},gap{},depth{};
};
// Two planar contact rectangles for each straight deposit segment.
// The vectors span the full length and contact width from the same corner.
struct WeldStrip {
    kernel::Vec3 start,along,across;
};
using WeldContacts=std::array<WeldStrip,2>;
struct Weld {
    std::string id;
    WeldDefinition definition;
    std::optional<WeldRoute> route;
    std::optional<kernel::BodySnapshot> solid;
    bool suppressed{};
    [[nodiscard]] double mass_kg() const {
        return solid&&!suppressed?std::abs(solid->scene_independent_data().volume)*definition.density_kg_m3*1e-9:0.;
    }
};
}
