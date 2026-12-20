#pragma once
#include <QColor>
#include <algorithm>
#include <array>

namespace zima::viewer {
inline QColor scalar_field_color(double value) {
    static const std::array<QColor,5> stops{QColor("#2460E0"),QColor("#00C8E0"),
        QColor("#30D050"),QColor("#FFE030"),QColor("#E83028")};
    const double x=std::clamp(value,0.,1.)*4;
    const unsigned i=std::min(3u,static_cast<unsigned>(x));const double t=x-i;
    return QColor::fromRgbF((1-t)*stops[i].redF()+t*stops[i+1].redF(),
        (1-t)*stops[i].greenF()+t*stops[i+1].greenF(),(1-t)*stops[i].blueF()+t*stops[i+1].blueF());
}
} // namespace zima::viewer
