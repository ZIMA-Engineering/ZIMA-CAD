#pragma once
#include <zima/document/document_session.hpp>

namespace zima::document {

// Retained last-valid geometry is repair context, never a valid motion input.
[[nodiscard]] bool flexibility_reference_source_available(const PartDocument&,const std::string& owner);
// Bind the entire native sweep and its two terminal station identities.
void bind_hose_sweep(const PartDocument&,BodyFlexibilityDefinition&,const std::string& feature);
// Exact attachment resolution, independent of display refinement. Creation may
// retain this real frame if subsequent region preparation fails.
[[nodiscard]] mechanisms::FlexibilityDefinition resolve_body_flexibility_frame(
    const DocumentSession&,const BodyFlexibilityDefinition&);

enum class FlexibilityPreparationIssue { MissingBody, MissingFeature, MissingReference,
    InvalidFrame, AmbiguousRegion, IncompatibleInterface, InvalidGeometry };
struct FlexibilityPreparationError : std::runtime_error {
    FlexibilityPreparationIssue issue;
    std::string identity;
    FlexibilityPreparationError(FlexibilityPreparationIssue value,std::string id)
        :std::runtime_error("Cannot prepare native Body flexibility"),issue(value),identity(std::move(id)){}
};

// Resolves stable selections on the current final Body, including native Boolean
// fragments and unambiguous trim/treatment closures. This is display deformation;
// its mesh deliberately offers no exact deformed modeling reference geometry.
// The session and its nominal BRep remain untouched. Each occurrence may own a
// separate evaluator over the same source. Source changes invalidate preparation.
class PreparedBodyFlexibility {
public:
    PreparedBodyFlexibility(const DocumentSession&,const BodyFlexibilityDefinition&);
    [[nodiscard]] bool source_current() const;
    // Both motions are deltas from construction, expressed in the Part frame.
    [[nodiscard]] mechanisms::FlexibilityResult move_ends(const kernel::RigidTransform& first,const kernel::RigidTransform& last,mechanisms::HoseRoll* roll=nullptr);
    [[nodiscard]] mechanisms::FlexibilityResult move_to(double);
    [[nodiscard]] const kernel::ViewerMesh& mesh() const { return display_; }
    [[nodiscard]] const kernel::ViewerMesh& nominal_mesh() const { return nominal_->mesh; }
    [[nodiscard]] const mechanisms::FlexibilityDefinition& definition() const { return motion_->definition(); }
    [[nodiscard]] const auto& face_roles() const { return face_roles_; }
    [[nodiscard]] double coordinate() const { return motion_->coordinate(); }
    [[nodiscard]] bool preserves_coil_sections() const { return motion_->preserves_coil_sections(); }
    [[nodiscard]] kernel::RigidTransform moving_attachment() const {
        auto result=motion_->moving_attachment();
        result.translation.x+=moving_offset_.x;result.translation.y+=moving_offset_.y;result.translation.z+=moving_offset_.z;
        return result;
    }
private:
    void publish_samples();
    PreparedBodyFlexibility(const DocumentSession&,const BodyFlexibilityDefinition&,double preview_angle);
    const DocumentSession* session_{};
    const PartDocument* document_{};
    std::uint64_t generation_{};
    BodyFlexibilityDefinition authored_;
    double preview_angle_{};
    kernel::Vec3 moving_offset_{};
    kernel::BodySnapshot nominal_;
    kernel::ViewerMesh display_;
    std::vector<mechanisms::FlexibilityRole> face_roles_;
    std::vector<std::size_t> edge_offsets_,point_offsets_;
    std::unique_ptr<mechanisms::PreparedFlexibility> motion_;
};
}
