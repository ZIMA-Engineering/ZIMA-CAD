#pragma once
#include <Geom_BSplineSurface.hxx>
#include <nlohmann/json.hpp>
#include <cmath>
#include <stdexcept>

namespace zima::interchange::blender {
using Json = nlohmann::json;

inline void check(bool valid, const char* code) {
    if (!valid)
        throw std::invalid_argument(code);
}

struct Axis {
    int count, degree;
    bool endpoint;
    int size() const { return endpoint ? count - degree + 1 : count + degree + 1; }
    void knots(NCollection_Array1<double>& t, NCollection_Array1<int>& m) const {
        for (int i = 1; i <= size(); ++i) {
            t(i) = double(i - 1 - (endpoint ? 0 : degree)) / (count - degree);
            m(i) = endpoint && (i == 1 || i == size()) ? degree + 1 : 1;
        }
    }
};

inline Axis direction(const Json& values) {
    check(values.is_array() && values.size() == 3 && values.at(0).is_number_integer() &&
              values.at(1).is_number_integer() && values.at(2).is_boolean(),
          "axis");
    check(values.at(0) >= 2 && values.at(0) <= 256 && values.at(1) >= 2 && values.at(1) <= 6 &&
              values.at(1) <= values.at(0),
          "order");
    return {values.at(0).get<int>(), values.at(1).get<int>() - 1, values.at(2).get<bool>()};
}

inline occ::handle<Geom_BSplineSurface> surface(const Json& input) {
    check(input.at("schema") == "zc-blender-net/1", "schema");
    auto u = direction(input.at("u")), v = direction(input.at("v"));
    const auto& net = input.at("xyzw_mm");
    check(net.is_array() && int(net.size()) == u.count * v.count, "pole-count");
    NCollection_Array2<gp_Pnt> points(1, u.count, 1, v.count);
    NCollection_Array2<double> weights(1, u.count, 1, v.count);
    for (int i = 0; i < u.count * v.count; ++i) {
        const auto& p = net.at(i);
        check(p.is_array() && p.size() == 4, "pole");
        for (const auto& item : p)
            check(item.is_number() && std::abs(item.get<double>()) < 1.e9, "coordinate");
        const auto w = p.at(3).get<double>();
        check(w > 1.e-10, "weight");
        points(i % u.count + 1, i / u.count + 1) =
            gp_Pnt(p.at(0).get<double>(), p.at(1).get<double>(), p.at(2).get<double>());
        weights(i % u.count + 1, i / u.count + 1) = w;
    }
    NCollection_Array1<double> tu(1, u.size()), tv(1, v.size());
    NCollection_Array1<int> mu(1, u.size()), mv(1, v.size());
    u.knots(tu, mu);
    v.knots(tv, mv);
    occ::handle<Geom_BSplineSurface> patch =
        new Geom_BSplineSurface(points, weights, tu, tv, mu, mv, u.degree, v.degree);
    if (!u.endpoint || !v.endpoint)
        patch->Segment(0., 1., 0., 1.);
    return patch;
}

} // namespace zima::interchange::blender
