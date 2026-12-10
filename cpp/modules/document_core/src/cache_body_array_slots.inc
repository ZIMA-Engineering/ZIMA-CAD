// Inspect the already validated DAG in each semantic context in which it is
// reached. A shared parent can also appear outside the Body schema: that route
// must disqualify its child arrays, even when their literal reference slot is
// the same slot already visited through a supported Body route.
std::unordered_set<Json*> body_array_slots(Json& root, Json& values) {
    enum class Context { Other, Cache, Body, Bodies, BodyRows, Histories,
        History, Frames, Frame, Copy, References, ReferenceRows, Bindings, Array };
    std::unordered_set<Json*> allowed, blocked;
    std::vector<std::uint32_t> visited(values.size());
    const auto child_context = [](Context context, std::string_view key,
            const Json& parent) {
        switch (context) {
        case Context::Cache: {
            const auto format = parent.find("format");
            if (key == "final" && format != parent.end() && format->is_string() &&
                    *format == "zima-final-body-result-v2") return Context::Body;
            break;
        }
        case Context::Body:
            if (key == "edges" || key == "face_references" || key == "edge_references" ||
                    key == "point_references" || key == "triangle_references") return Context::Array;
            if (key == "kernel_bindings") return Context::Bindings;
            if (key == "original_references") return Context::References;
            if (key == "solid_state_reference_views") return Context::ReferenceRows;
            if (key == "measurement_sources") return Context::Bodies;
            if (key == "body_histories") return Context::Histories;
            if (key == "incremental_history") return Context::History;
            break;
        case Context::Bodies: return Context::Body;
        case Context::BodyRows: return Context::Bodies;
        case Context::Histories:
            if (key == "boundaries") return Context::BodyRows;
            if (key == "inputs" || key == "outputs") return Context::Bodies;
            break;
        case Context::History:
            if (key == "frames") return Context::Frames;
            break;
        case Context::Frames: return Context::Frame;
        case Context::Frame:
            if (key == "native") return Context::Body;
            if (key == "references") return Context::References;
            if (key == "originals") return Context::Bodies;
            if (key == "copy") return Context::Copy;
            break;
        case Context::Copy:
            if (key == "operand" || key == "caps" || key == "solid") return Context::Body;
            break;
        case Context::References:
            if (key == "references" || key == "edge_splines" || key == "edge_sheets") return Context::Array;
            break;
        case Context::ReferenceRows: return Context::References;
        case Context::Bindings:
            if (key == "faces" || key == "edges" || key == "vertices") return Context::Array;
            break;
        default: break;
        }
        return Context::Other;
    };
    std::function<void(Json&, Context)> visit = [&](Json& value, Context context) {
        if (value.is_object() && value.contains(reference_key)) {
            (context == Context::Array ? allowed : blocked).insert(&value);
            const auto index = value.at(reference_key).get<std::size_t>();
            const auto bit = std::uint32_t{1} << static_cast<unsigned>(context);
            if (visited.at(index) & bit) return;
            visited[index] |= bit;
            visit(values.at(index), context);
            return;
        }
        if (!value.is_structured()) return;
        for (auto item = value.begin(); item != value.end(); ++item) {
            const auto key = value.is_object() ? std::string_view(item.key()) : std::string_view{};
            visit(*item, child_context(context, key, value));
        }
    };
    visit(root, Context::Cache);
    for (auto* slot : blocked) allowed.erase(slot);
    return allowed;
}
