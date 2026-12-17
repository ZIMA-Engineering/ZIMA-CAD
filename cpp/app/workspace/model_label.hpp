#pragma once

#include <zima/document/file_path.hpp>
#include <QString>

namespace zima::app {
// Keep the active editing document recognizable by its tab label, including
// unsaved models and Family members that share a source file.
inline QString model_label(const auto& state) {
    const auto& model = state.session.document();
    return state.path.empty() || !model.family.parent_id.empty()
        ? QString::fromStdString(model.name)
        : QString::fromStdString(document::path_to_utf8(state.path.filename()));
}
}
