#pragma once

#include "tool_button_style.hpp"
#include <QPalette>

namespace zima::app {
// The Tree header can retain its previous palette when the theme changes.
// Resolve the navigation label from the application palette each time.
inline QString document_kind_button_style(const QPalette& palette) {
    const auto text = palette.color(QPalette::Window).lightness() >= 128
        ? QColor(Qt::black) : palette.color(QPalette::ButtonText);
    return command_button_style() +
        QStringLiteral("QToolButton#documentKindButton:enabled {color:%1;}").arg(text.name());
}
}  // namespace zima::app
