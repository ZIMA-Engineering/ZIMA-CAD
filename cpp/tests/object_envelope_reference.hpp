// Frozen scalar implementation for exact-output regression checks.
#pragma once
#include <zima/kernel/dimension_layout.hpp>
namespace zima::object_envelope_reference {
using namespace zima::kernel;
inline std::map<ObjectEnvelopeKey, ModelEnvelope>
object_envelopes(const ViewerMesh &mesh, std::map<ObjectEnvelopeKey, ModelEnvelope> result = {}) {
    for (const auto &[key, frame] : mesh.annotation_frames)
        result.try_emplace(key, frame);
    if (!result.contains({}) || !result.at({}).valid)
        result[{}] = model_envelope(mesh);
    // Consecutive samples usually belong to one occurrence. Map insertions
    // preserve these pointers; reuse only the lookup, never calculated bounds.
    const ObjectEnvelopeKey *last_key = nullptr;
    ModelEnvelope *last_bounds = nullptr;
    const auto add = [&](const auto &ref, Vec3 point) {
        if (!ref.valid()) return;
        if (!last_key || last_key->first != ref.owner_id || last_key->second != ref.instance_path) {
            const auto entry = result.try_emplace(ObjectEnvelopeKey{ref.owner_id, ref.instance_path}).first;
            last_key = &entry->first;
            last_bounds = &entry->second;
        }
        last_bounds->include(point);
    };
    const auto triangles = [&](const auto &packet) {
        for (std::size_t i = 0; i < packet.triangles.size(); ++i)
            if (i / 3 < packet.triangle_references.size() &&
                packet.triangles[i] < packet.vertices.size())
                add(packet.triangle_references[i / 3], packet.vertices[packet.triangles[i]]);
    };
    triangles(mesh);
    triangles(mesh.original_references);
    for (const auto *edges : {&mesh.edges, &mesh.original_references.edges})
        for (const auto &edge : *edges)
            for (auto point : edge.points)
                add(edge.reference, point);
    for (const auto &point : mesh.points)
        add(point.reference, point.position);
    for (const auto &point : mesh.original_references.points)
        add(point.reference, point.position);
    // A display axis must not inflate its owner's geometric envelope.
    // Only axis-only objects without geometry derive bounds from display span.
    std::set<ObjectEnvelopeKey> geometric_frames;
    for(const auto& [key,frame]:result)if(frame.valid)geometric_frames.insert(key);
    for (const auto *axes : {&mesh.axes, &mesh.original_references.axes})
        for (const auto &axis : *axes) {
            if(geometric_frames.contains({axis.reference.owner_id,axis.reference.instance_path}))continue;
            const double length = std::hypot(axis.direction.x, axis.direction.y, axis.direction.z);
            if (length > 1e-12)
                for (double sign : {-1., 1.})
                    add(axis.reference, {axis.point.x + sign * axis.direction.x *
                                                            axis.display_length / (2 * length),
                                         axis.point.y + sign * axis.direction.y *
                                                            axis.display_length / (2 * length),
                                         axis.point.z + sign * axis.direction.z *
                                                            axis.display_length / (2 * length)});
        }
    return result;
}
}
