#pragma once
#include <zima/document/viewer_packet_json.hpp>

namespace zima::document {
// The same packet and row encoders as serialize_body_result. Callers must
// stream edge_references and edges in mesh order into the empty array slots.
[[nodiscard]] nlohmann::json streamed_viewer_packet(const kernel::ViewerMesh& mesh);
[[nodiscard]] nlohmann::json viewer_edge_reference_json(const kernel::ViewerEdge& edge);
[[nodiscard]] nlohmann::json viewer_edge_json(const kernel::ViewerEdge& edge,CacheStorageSources* cache_sources=nullptr);
}
