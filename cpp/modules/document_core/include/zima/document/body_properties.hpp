#pragma once
#include <zima/kernel/inertia.hpp>
#include <string>
#include <vector>
namespace zima::document {
struct PartDocument;
struct BodyProperties {
    std::string id,name,body_id,after_object_id;
    kernel::Vec3 rotation_degrees;
    bool visible{true};
    double volume{},area{};
    std::optional<double> density_kg_mm3;
    std::optional<kernel::VolumeIntegrals> integrals;
    std::optional<kernel::Vec3> surface_centroid;
    // Keep geometric volume integrals separate from mixed-material mass moments.
    std::optional<kernel::VolumeIntegrals> mass_integrals;
    [[nodiscard]] std::optional<kernel::Vec3> centroid() const {
        if(mass_integrals)return mass_integrals->centroid;
        return integrals?std::optional{integrals->centroid}:surface_centroid;
    }
    std::string error;
    bool operator==(const BodyProperties&) const = default;
};
// All records use current cached solid results at their own stable boundary.
void refresh_body_properties(PartDocument&,const std::vector<kernel::BodyResult>&);
[[nodiscard]] BodyProperties evaluate_body_properties(const PartDocument&,const std::vector<kernel::BodyResult>&,BodyProperties);
struct BodyPropertiesInput { const kernel::BodyResult* body{}; kernel::Vec3 translation,rotation; std::string id; };
[[nodiscard]] std::vector<BodyPropertiesInput> body_properties_inputs(const PartDocument&,const std::vector<kernel::BodyResult>&,const BodyProperties&);
[[nodiscard]] kernel::ViewerMesh body_properties_origin(const BodyProperties&,const std::string& label = "Center of gravity");
[[nodiscard]] kernel::ViewerMesh body_properties_origins(const PartDocument&,const std::string& label = "Center of gravity",const std::string& before = {});
// Only preceding saved analysis frames may drive a consumer. Visibility does not
// invalidate an existing reference. Geometry is in Part coordinates.
[[nodiscard]] bool body_properties_precedes(const PartDocument&,const BodyProperties&,const std::string& before);
[[nodiscard]] kernel::ViewerReferenceGeometry body_properties_reference_geometry(const PartDocument&,const std::string& before = {});
void remove_body_properties_references(const PartDocument&,kernel::ViewerReferenceGeometry&);
[[nodiscard]] std::string serialize_body_properties(const std::vector<BodyProperties>&);
[[nodiscard]] std::vector<BodyProperties> parse_body_properties(const std::string&);
} // namespace zima::document
