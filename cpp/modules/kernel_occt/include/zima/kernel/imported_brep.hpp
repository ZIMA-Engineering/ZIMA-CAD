#pragma once

#include <zima/kernel/occt_kernel.hpp>
#include <TopoDS_Shape.hxx>
#include <map>

namespace zima::kernel {
// The adapter owns source identities. The kernel binds them to the same
// self-contained archive used by the other imported-body transactions.
FrozenStepComponent freeze_imported_brep(const TopoDS_Shape& shape,
    const std::map<std::string, TopoDS_Shape>& references);
}
