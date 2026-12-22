#pragma once

#include <filesystem>
#include <string>

class QApplication;

namespace zima::app {
class AssemblyWorkspaceWindow;

struct GuiVerificationPaths {
    std::filesystem::path fixtures;
    std::filesystem::path config;
};

GuiVerificationPaths gui_verification_paths();
bool activate_test_body(QApplication&, AssemblyWorkspaceWindow&, const std::string& id);
int verify_application_tools_ui(QApplication&, const std::filesystem::path& directory);
int verify_sheet_state_ui(QApplication&, const std::filesystem::path& directory);
} // namespace zima::app
