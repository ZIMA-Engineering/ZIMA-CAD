#pragma once
#include <filesystem>
#include <functional>
#include <memory>
class QAction;
class QTreeWidgetItem;
class QApplication;
namespace zima::viewer { struct ViewerCandidate; }
namespace zima::app {
class AssemblyWorkspaceWindow;
class WireFemWorkspace : public std::enable_shared_from_this<WireFemWorkspace> {
public:
    static void start(AssemblyWorkspaceWindow&,unsigned study_id=0);
    static void populate(AssemblyWorkspaceWindow&);
    static bool clear_selection(AssemblyWorkspaceWindow&);
    static bool active(AssemblyWorkspaceWindow&);
    static void leave(AssemblyWorkspaceWindow&,bool restore);
    static bool confirm(AssemblyWorkspaceWindow&,const viewer::ViewerCandidate&,bool inspect);
    static bool tree(AssemblyWorkspaceWindow&,QTreeWidgetItem*,bool inspect);
    static bool stop_pick(AssemblyWorkspaceWindow&);
    static bool scene(AssemblyWorkspaceWindow&);
    static void toolbar(AssemblyWorkspaceWindow&,const std::function<void(QAction*)>&);
    static int verify(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
private:
    struct State;
    std::shared_ptr<State> state_;
};
} // namespace zima::app
