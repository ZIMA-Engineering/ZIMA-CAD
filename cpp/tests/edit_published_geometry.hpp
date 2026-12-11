#pragma once
#include <zima/kernel/immutable_vector.hpp>

namespace zima::test {
// Test source changes publish a fresh snapshot, just as projection/loading do.
template<class T,class Edit>
void edit_published(kernel::ImmutableVector<T>& geometry,Edit edit) {
    auto values=geometry.get();
    edit(values);
    geometry=std::move(values);
}
}
