#pragma once
#include <zima/assembly/planar_motion_input.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/motion_guides.hpp>

namespace zima::app {
inline std::string motion_value_label(const viewer::MeshView& view,double value,bool angular) {
    kernel::ViewerDimension dimension;dimension.value=value;
    dimension.kind=angular?kernel::ViewerDimensionKind::Angular:kernel::ViewerDimensionKind::Linear;
    dimension.unit_suffix=angular?" °":" mm";
    return view.dimension_label_text(dimension).toStdString();
}
inline void present_motion_handle(viewer::MotionControl& control,const assembly::MotionInputHandle& handle,
        const viewer::MeshView& view,double radius) {
    control.grip=handle.position;
    control.guides=viewer::motion_guides(handle.center,handle.position,handle.direction,handle.normal,
        handle.angular,handle.value,handle.lower,handle.upper,radius);
    control.value_label=motion_value_label(view,handle.angular?handle.value*180./std::numbers::pi:handle.value,handle.angular);
}
}
