#include <zima/sketcher/profile_transfer.hpp>

namespace zima::sketcher {
Sketch detached_profile_copy(const Sketch& source,const Sketch& destination) {
    source.validate();
    if(destination.id.empty()||destination.id==source.id)
        throw std::invalid_argument("The Sketch already belongs to another container.");
    auto result=source;
    std::vector<std::string> references;
    references.reserve(result.external_references.size());
    for(const auto& reference:result.external_references)references.push_back(reference.id);
    if(!references.empty())result.retire_external_references(references);
    result.id=destination.id;
    result.owner_container_id=destination.owner_container_id;
    result.name=destination.name;
    result.suppressed=destination.suppressed;
    result.drawing_template=destination.drawing_template;
    result.plane=destination.plane;
    result.plane_auto=destination.plane_auto;
    result.plane_offset=destination.plane_offset;
    result.plane_reference_owner_id=destination.plane_reference_owner_id;
    result.resolved_origin=destination.resolved_origin;
    result.resolved_x_axis=destination.resolved_x_axis;
    result.resolved_y_axis=destination.resolved_y_axis;
    result.resolved_normal=destination.resolved_normal;
    for(auto& layout:result.dimension_layouts)
        if(layout.owner_id==source.id)layout.owner_id=result.id;
    result.validate();
    return result;
}
}
