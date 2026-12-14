#pragma once

#include "reader.hpp"
#include <TopoDS_Solid.hxx>
#include <map>

namespace zima::proe_neutral {

// Only the final material shape. No feature replay or inferred constraints.
using References = std::map<std::string, TopoDS_Shape>;
TopoDS_Solid buildSolid(const Part& part, References* references = nullptr);

} // namespace zima::proe_neutral
