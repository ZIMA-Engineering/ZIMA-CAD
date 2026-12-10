#pragma once
#include <zima/assembly/assembly_document.hpp>

namespace zima::assembly {
// Validate the ordinary scene inputs without allocating a disposable complete
// display packet. Immutable source topology and authored datums stay authoritative.
void validate_scene_input(const AssemblyDocument&);

// The ordinary scene builder and small annotation updates use one occurrence
// transformation, including native reference paths, exact curves and frames.
void append_occurrence_mesh(kernel::ViewerMesh& target,const kernel::ViewerMesh& source,
    const PartOccurrence&,double* frame_milliseconds=nullptr,bool prepare_frames=true);
}
