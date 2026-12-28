#pragma once
#include <zima/workspace/model_calculation.hpp>
#include <functional>
namespace zima::workspace {
bool regenerate_component_inputs(Workspace&,const kernel::OcctKernel&,const std::string&,
    const PartCalculationPolicy&,const std::function<void(Workspace&,const std::string&)>&);
}
