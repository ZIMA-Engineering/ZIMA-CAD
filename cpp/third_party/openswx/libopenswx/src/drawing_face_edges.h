// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors

#pragma once

// drawing_face_edges.h — edges of shaded views from their face meshes.
//
// SolidWorks stores no edges for some shaded views. It draws the borders of
// the faces and the silhouettes of the curved ones, both from the mesh.

#include <span>
#include <vector>

#include "openswx/drawing_geometry.h"

namespace openswx::internal {

/// Returns the borders and silhouettes of `faces` for an observer in the
/// direction `to_observer`, in the coordinates of the model. A border between
/// two faces is returned once, the seam of a closed face not at all.
std::vector<Line3D> FindFaceEdges(std::span<const FaceTessellation> faces,
                                  Vec3 to_observer);

}  // namespace openswx::internal
