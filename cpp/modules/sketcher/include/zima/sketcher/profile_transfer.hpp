#pragma once
#include <zima/sketcher/sketch.hpp>

namespace zima::sketcher {
// Copy authored local (u,v) geometry into an existing destination identity and
// frame. External source contacts are explicitly detached through the ordinary
// native-reference retirement path. No projection, solve or source mutation.
// Geometry IDs remain stable inside the destination Sketch's own namespace.
[[nodiscard]] Sketch detached_profile_copy(const Sketch& source,const Sketch& destination);
}
