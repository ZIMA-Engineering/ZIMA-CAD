#pragma once

#include "reader.hpp"
#include <TopoDS_Solid.hxx>

namespace zima::proe_neutral {

// Only the final material shape. No feature replay or inferred constraints.
TopoDS_Solid buildSolid(const Part& part);

} // namespace zima::proe_neutral
