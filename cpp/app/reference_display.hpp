#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <QString>
#include <QObject>
#include <optional>
#include <set>
namespace zima::app {
// Display numbering is local to an owner/occurrence. Persisted semantic IDs
// remain untouched; no kernel topology traversal is performed by the UI.
template<class Reference>
std::optional<QString> reference_display_label(const Reference& wanted,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    const std::string wanted_path = [&] {
        if constexpr (requires { wanted.instance_path.encoded(); }) return wanted.instance_path.encoded();
        else return wanted.instance_path;
    }();
    if(wanted.semantic_key.starts_with(kernel::edge_midpoint_prefix)) {
        const kernel::VertexReference reference{wanted.owner_id,wanted.semantic_key,wanted_path};
        if(kernel::find_edge_midpoint(geometry,reference)||std::ranges::any_of(geometry.points,
                [&](const auto& point){return point.reference==reference;}))return QObject::tr("Střed hrany");
        return std::nullopt;
    }
    if (wanted.semantic_key.starts_with(kernel::placement_route_prefix)) {
        if (kernel::placement_route_pieces(geometry.edges,wanted.owner_id,wanted.semantic_key,wanted_path).empty())
            return std::nullopt;
        return QObject::tr("Celá dráha");
    }
    const auto number = [&](const auto& entries, const auto& descriptor) {
        std::set<std::string> seen;
        for (const auto& entry : entries) {
            const auto& ref = descriptor(entry);
            if (ref.owner_id != wanted.owner_id || ref.instance_path != wanted_path) continue;
            seen.insert(ref.semantic_key);
            if (ref.semantic_key == wanted.semantic_key) return static_cast<int>(seen.size());
        }
        return 0;
    };
    const auto identity=[](const auto& ref)->const auto& {return ref;};
    const auto descriptor=[](const auto& item)->const auto& {return item.reference;};
    const int face=number(geometry.triangle_references,identity);
    // Stop at the first kind used by the label's existing precedence. A face
    // label does not need another complete scan of all edges, points and axes.
    // Numbering still uses the complete owner/occurrence source packet.
    const int axis=face?0:number(geometry.axes,descriptor);
    const int edge=(face||axis)?0:number(geometry.edges,descriptor);
    const int point=(face||axis||edge)?0:number(geometry.points,descriptor);
    if (!(face||edge||point||axis)) return std::nullopt;
    std::string source_storage;
    const auto key=QString::fromStdString(std::string(
        zima::kernel::construction_source_key(
            wanted.semantic_key,source_storage)));
    if(key.startsWith("origin:plane:"))return QObject::tr("Rovina %1").arg(key.sliced(13).toUpper());
    if(key.startsWith("origin:axis:"))return QObject::tr("Osa %1").arg(key.sliced(12).toUpper());
    if(key=="origin:point")return QObject::tr("Počátek");
    if(key=="plane")return QObject::tr("Rovina");
    if(face)return QObject::tr("Plocha %1").arg(face);
    if(axis)return QObject::tr("Osa %1").arg(axis);
    if(edge)return QObject::tr("Hrana %1").arg(edge);
    return QObject::tr("Bod %1").arg(point);
}
}
