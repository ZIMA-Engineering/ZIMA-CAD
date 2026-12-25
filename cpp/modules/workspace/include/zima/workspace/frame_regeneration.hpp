#pragma once
#include <zima/workspace/model_calculation.hpp>

namespace zima::workspace {
// The caller owns the stock catalogue and any unpublished generated files.
// The frame update consumes refreshed references before cuts and welds run.
using FrameRefresh=std::function<bool(Workspace&,assembly::AssemblyDocument&)>;
void regenerate_assembly(Workspace&,const kernel::OcctKernel&,const std::string&,
                         const PartCalculationPolicy&,const FrameRefresh&);
}
