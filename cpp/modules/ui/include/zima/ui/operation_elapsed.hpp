#pragma once

#include <QString>

namespace zima::ui {
class OperationActivity;
// Monotonic elapsed duration, shared by the activity overlay and result feedback.
[[nodiscard]] qint64 operation_elapsed_milliseconds(const OperationActivity& activity);
[[nodiscard]] QString operation_elapsed_text(const QString& message, qint64 milliseconds);
}
