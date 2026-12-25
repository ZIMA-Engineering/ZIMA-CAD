#pragma once
#include <QPalette>
#include <QColor>

namespace zima::viewer {
struct ViewTheme {
    QColor bottom;
    QColor top;
    QColor foreground;
};
// Keep geometry and dimension contrast stable when the desktop palette changes.
inline ViewTheme view_theme(const QPalette&) {
    return {QColor(23,27,33), QColor(59,70,84), QColor(Qt::white)};
}
} // namespace zima::viewer
