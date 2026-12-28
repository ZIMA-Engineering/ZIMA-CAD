#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/mechanisms/flexibility.hpp>

namespace zima::mechanisms {

// One length budget per interval. Synthetic rounding stations are kept as
// separate intervals so a fillet cannot silently lend length to a straight.
struct HosePath {
    std::vector<kernel::Sweep3DRequest::PathSegment> spans;
    bool lock_start{}, lock_end{};
    double radius{}, bias{.5};
    double taut_travel{}; // derived once from nominal length and chord
};
double hose_span_length(const kernel::Sweep3DRequest::PathSegment&,double tolerance);

class PreparedHose {
public:
    PreparedHose(const FlexibilityDefinition&,const std::vector<FlexibilitySample>&);
    bool evaluate(double,const std::vector<FlexibilitySample>&,std::vector<FlexibilitySample>&,kernel::RigidTransform&) const;
private:
    struct Data;
    std::shared_ptr<const Data> data_;
};
}
