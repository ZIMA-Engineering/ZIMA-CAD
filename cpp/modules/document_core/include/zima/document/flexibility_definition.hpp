#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/mechanisms/flexibility.hpp>
#include <nlohmann/json_fwd.hpp>

namespace zima::document {

// Select native feature ancestry, optionally narrowed to an exact final face.
// Triangle indices and display subdivisions are never authored selections.
struct FlexibilityRegion {
    std::string feature_id;
    std::optional<kernel::FaceReference> face;
    mechanisms::FlexibilityRole role{mechanisms::FlexibilityRole::Deforming};
    bool operator==(const FlexibilityRegion&) const = default;
};

struct BodyFlexibilityDefinition {
    std::string id{kernel::make_stable_id()};
    std::string input_id{kernel::make_stable_id()};
    std::string name,body_id;
    mechanisms::FlexibilityKind kind{mechanisms::FlexibilityKind::HelicalSpring};
    kernel::VertexReference fixed_point,moving_point;
    // A leaf's signed bend normal; a spring may use it to orient its helpers.
    std::optional<kernel::FaceReference> bend_plane;
    // Last resolved Part-space frame, retained for repair after reference loss.
    // It does not authorize evaluating a definition with missing references.
    kernel::RigidTransform last_frame;
    double nominal_length{};
    std::optional<double> lower,upper; // signed mm / degrees, zero is nominal
    std::vector<FlexibilityRegion> regions;
    double minimum_bend_radius{},bow_bias{.5};
    bool operator==(const BodyFlexibilityDefinition&) const = default;
};

// Structural validation deliberately permits missing Bodies/features. A lost
// reference must remain persistable and repairable with its last valid frame.
void validate_flexibility_definitions(const std::vector<BodyFlexibilityDefinition>&);
[[nodiscard]] nlohmann::json flexibility_definitions_json(const std::vector<BodyFlexibilityDefinition>&);
[[nodiscard]] std::vector<BodyFlexibilityDefinition> flexibility_definitions_from_json(const nlohmann::json&);

} // namespace zima::document
