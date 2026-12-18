#pragma once
#include <functional>
#include <QString>

class QMainWindow;
class QToolBar;
namespace zima::viewer { class MeshView; }

namespace zima::app {
void install_trail(QMainWindow* window, QToolBar* toolbar,
                   std::function<QString()> directory,
                   std::function<viewer::MeshView*()> view);
void trail_console_command(QMainWindow* window, const QString& command);
int verify_trail(QMainWindow* window, const QString& directory, const std::function<void()>& model);
}
