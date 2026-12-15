#pragma once
#include <zima/drawing/drawing_document.hpp>
#include <functional>
#include <map>
#include <mutex>

namespace zima::drawing::detail {
// Borrow only from an immutable input mesh held by InteractiveProjection.
// Camera clipping, contours and all generated curves remain per view.
struct ProjectionProfiles {
    using FaceKey=std::tuple<std::string,std::string,std::string>;
    std::once_flag prepared;
    std::map<FaceKey,std::shared_ptr<const kernel::SurfaceGeometry>> surfaces;
    std::map<FaceKey,std::vector<const kernel::ViewerEdge*>> boundaries;
    std::vector<std::reference_wrapper<const kernel::FaceReference>> faces;
};

kernel::ViewerMesh profile_mesh(const kernel::ViewerMesh&,const ProjectionCamera&,ProjectionProfiles&);
}
