#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <algorithm>

namespace zima::app {
// Completing physical integrals replaces an immutable BodyResult but retains
// its exact solid and topology bindings. FEM depends on those inputs, not the
// allocation containing volume/mass metadata. This proof deliberately requires
// shared immutable archives/bindings; equal-looking display meshes are not proof.
inline bool same_fem_source_geometry(const kernel::BodySnapshot& before,
        const kernel::BodySnapshot& after) {
    if(before.shares_with(after))return true;
    const auto& a=before.get();const auto& b=after.get();
    if(a.source_fingerprint.empty()||a.source_fingerprint!=b.source_fingerprint||
            a.kernel_shape.empty()||!a.kernel_shape.shares_with(b.kernel_shape)||
            a.kernel_placements!=b.kernel_placements||a.solid_present!=b.solid_present||
            a.calculation_errors!=b.calculation_errors||
            !a.kernel_faces.shares_with(b.kernel_faces)||
            !a.kernel_edges.shares_with(b.kernel_edges)||
            !a.kernel_vertices.shares_with(b.kernel_vertices)||
            a.kernel_compound_bodies!=b.kernel_compound_bodies)return false;
    // Sheet thickness limits the FEM element size independently of the B-Rep.
    if(!std::ranges::equal(a.mesh.triangle_references,b.mesh.triangle_references,
            [](const auto& x,const auto& y){return x.sheet_thickness==y.sheet_thickness;}))return false;
    for(const auto& id:a.kernel_compound_bodies) {
        const auto x=a.body_outputs.find(id),y=b.body_outputs.find(id);
        if(x==a.body_outputs.end()||y==b.body_outputs.end()||
                !same_fem_source_geometry(x->second,y->second))return false;
    }
    return true;
}
}
