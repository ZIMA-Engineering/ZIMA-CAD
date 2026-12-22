#pragma once
#include <zima/document/relation_program.hpp>
#include <span>
#include <limits>

namespace zima::document {

// Second-order forward differentiation with respect to one scalar input.
// Prepare once per parameter set. Each evaluator owns its scratch registers.
struct RelationJet {
    double value{}, first{}, second{};
};
struct RelationSample {
    double max_phase_rate{};
    bool on_branch{};
    // Newton step to the nearest abs/min/max switch, in input coordinates.
    double branch_step{std::numeric_limits<double>::infinity()};
};
class RelationFunction {
public:
    RelationFunction(const RelationProgram&, const RelationInputs&, const std::string& variable,
                     const std::vector<std::string>& outputs);
    // At a branch tie, side specifies the one-sided limit in input coordinates.
    RelationSample evaluate(double input, std::span<RelationJet> output, int side=1);
private:
    struct Plan;
    std::shared_ptr<const Plan> plan_;
    std::vector<RelationJet> registers_;
};
}
