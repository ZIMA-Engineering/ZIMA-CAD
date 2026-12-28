#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/mechanisms/flexibility.hpp>

namespace zima::mechanisms {

// One length budget per interval. Synthetic rounding stations are kept as
// separate intervals so a fillet cannot silently lend length to a straight.
struct HosePath {
    std::vector<kernel::Sweep3DRequest::PathSegment> spans;
    bool lock_start{}, lock_end{};
    bool lock_first_grip{}; // shared station between the first two spans
    double radius{}, bias{.5};
    double taut_travel{}; // derived once from nominal length and chord
};
// Native tangent is local X, so the first rotation ring controls roll.
kernel::RigidTransform hose_fitting_frame(const FlexibilityDefinition&,bool last);
double hose_span_length(const kernel::Sweep3DRequest::PathSegment&,double tolerance);

class PreparedHose {
public:
    PreparedHose(const FlexibilityDefinition&,const std::vector<FlexibilitySample>&);
    bool evaluate(double,const std::vector<FlexibilitySample>&,std::vector<FlexibilitySample>&,kernel::RigidTransform&) const;
    bool evaluate_ends(const kernel::RigidTransform&,const kernel::RigidTransform&,
        const std::vector<FlexibilitySample>&,std::vector<FlexibilitySample>&,double& travel,HoseRoll&) const;
private:
    struct Data;
    std::shared_ptr<const Data> data_;
};
}
