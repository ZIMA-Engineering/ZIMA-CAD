#pragma once
#include <filesystem>
class QApplication;
namespace zima::app {
class AssemblyWorkspaceWindow;
int verify_assembly_navigation_ui(QApplication&, AssemblyWorkspaceWindow&, const std::filesystem::path&);
}
