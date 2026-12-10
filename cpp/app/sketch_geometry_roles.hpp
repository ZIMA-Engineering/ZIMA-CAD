#pragma once
#include "resource_icon.hpp"
#include <zima/sketcher/sketch.hpp>
#include <QObject>
#include <optional>

namespace zima::app {
using SketchGeometryRole=sketcher::GeometryRole;

inline QString sketch_geometry_role_label(SketchGeometryRole role) {
    switch(role) {
    case SketchGeometryRole::Profile:return QObject::tr("Profile");
    case SketchGeometryRole::Construction:return QObject::tr("Construction");
    case SketchGeometryRole::Centerline:return QObject::tr("Centerline");
    }
    return {};
}
inline QIcon sketch_geometry_role_icon(SketchGeometryRole role) {
    switch(role) {
    case SketchGeometryRole::Profile:return resource_icon("sketch-segment");
    case SketchGeometryRole::Construction:return resource_icon("sketch-auxiliary");
    case SketchGeometryRole::Centerline:return resource_icon("sketch-construction");
    }
    return {};
}
inline std::optional<SketchGeometryRole> sketch_geometry_role(
        const sketcher::Sketch& sketch,const std::string& id) {
    return sketch.geometry_role(id);
}
}
