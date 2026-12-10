#pragma once

#include <zima/kernel/geometry_kernel.hpp>
#include <QThreadPool>
#include <memory>
#include <utility>

namespace zima::app {
// Call only after every command callback borrowing this packet is disconnected.
// The worker owns plain immutable geometry; it never touches the document or UI.
inline void retire_reference_geometry(kernel::ViewerReferenceGeometry geometry) {
    if(geometry.triangle_references.size()+geometry.edges.size()+geometry.points.size()<65536)return;
    auto retired=std::make_shared<kernel::ViewerReferenceGeometry>(std::move(geometry));
    QThreadPool::globalInstance()->start([retired=std::move(retired)] {});
}
}
