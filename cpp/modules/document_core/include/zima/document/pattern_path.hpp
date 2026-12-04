#pragma once
#include <zima/document/derived_copy.hpp>
#include <zima/sketcher/sketch.hpp>

namespace zima::document {
// Original Sketch references, including the same authored axes already offered
// by its ordinary viewer packet. No tessellation defines the route or frame.
[[nodiscard]] kernel::ViewerReferenceGeometry pattern_sketch_reference_geometry(const sketcher::Sketch&);
// Reuse the owned Feature/Sweep Sketch frame and its ordinary plane references.
// The general container placement itself has already been resolved by its owner.
[[nodiscard]] sketcher::Sketch reframe_pattern_path_sketch(DerivedCopyParameters&,
    const std::string&,const Placement&,const kernel::ViewerReferenceGeometry&);
void resolve_pattern_path(DerivedCopyParameters&,const std::string&,const Placement&,
    const kernel::ViewerReferenceGeometry&);
}
