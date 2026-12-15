#pragma once
#include <zima/drawing/drawing_document.hpp>

namespace zima::drawing::detail {
struct ProjectionAdjacency;
// Reusable only for this exact immutable packet. Each camera still owns
// its silhouettes, depth, measurement geometry and projected strokes.
class InteractiveProjection {
public:
    explicit InteractiveProjection(std::shared_ptr<const kernel::ViewerMesh> source);
    void project(DrawingView&) const;
    const auto& source() const {return source_;}
private:
    std::shared_ptr<const kernel::ViewerMesh> source_;
    std::shared_ptr<ProjectionAdjacency> adjacency_;
};
}
