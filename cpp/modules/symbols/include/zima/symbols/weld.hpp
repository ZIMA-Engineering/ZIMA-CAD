#pragma once
#include <zima/symbols/definition.hpp>

namespace zima::symbols {
// A resistance spot between sheets has no arrow/other-side distinction.
// Only the native factory family has this convention. User-defined variants
// with similar names must keep their authored two-line layout.
inline bool is_interface_spot(const Definition& definition, const std::string& variant) {
    return definition.id=="ze:welding:iso2553:family" &&
        (variant.empty()?definition.default_variant:variant)=="SPOT/interface";
}
}
