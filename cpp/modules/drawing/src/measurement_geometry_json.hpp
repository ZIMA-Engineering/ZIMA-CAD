#pragma once
#include <nlohmann/json_fwd.hpp>
namespace zima::drawing {
struct DrawingView;
struct MeasurementCurve;
struct MeasurementPoint;
namespace detail {
[[nodiscard]] nlohmann::json measurement_json(const MeasurementCurve&);
[[nodiscard]] nlohmann::json measurement_json(const MeasurementPoint&);
void read_measurement_json(DrawingView&,const nlohmann::json&);
}
}
