#include "gui_verification.hpp"

#include "assembly_workspace_window.hpp"
#include "model_tree.hpp"
#include "../common/installation.hpp"

#include <QAction>
#include <QApplication>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMenu>
#include <QTimer>
#include <QTreeWidget>

namespace zima::app {

GuiVerificationPaths gui_verification_paths() {
    // Packaged checks must use the installed factory data and matching sources
    // even when the checkout used to build the executable still exists.
    const auto executable = QFileInfo(QCoreApplication::applicationFilePath()).filesystemFilePath();
    if (const auto installed = distribution::locate_installation(executable)) {
        const auto source = installed->root / "source" / installed->runtime.filename();
        return {source / "cpp/tests/fixtures", installed->runtime / "config"};
    }
    const auto cpp = std::filesystem::path(__FILE__).parent_path().parent_path();
    return {cpp / "tests/fixtures", cpp.parent_path() / "config"};
}

bool activate_test_body(QApplication& application, AssemblyWorkspaceWindow& window,
        const std::string& id) {
    auto* tree = window.findChild<QTreeWidget*>("documentTree");
    if (!tree) return false;
    QTreeWidgetItem* item = id.empty() ? model_tree_root(tree) : nullptr;
    for (QTreeWidgetItemIterator it(tree); !item && *it; ++it)
        if ((*it)->data(0, Qt::UserRole + 3).toString() == "part-body" &&
                (*it)->data(0, Qt::UserRole).toString().toStdString() == id) item = *it;
    if (!item) return false;
    for (auto* parent = item->parent(); parent; parent = parent->parent()) tree->expandItem(parent);
    tree->scrollToItem(item);
    bool invoked = false;
    // Cancel a pending callback before its stack captures expire if the menu never opens.
    QObject activation;
    QTimer::singleShot(0, &activation, [&] {
        auto* menu = window.findChild<QMenu*>("partActivationMenu");
        if (!menu) return;
        auto* action = menu->findChild<QAction*>(id.empty() ? "activatePartAction" : "activateBodyAction");
        if (!action || !action->isEnabled()) { menu->close(); return; }
        invoked = true; menu->setActiveAction(action);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(menu, &enter);
    });
    tree->customContextMenuRequested(tree->visualItemRect(item).center());
    application.processEvents(); QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    application.processEvents();
    return invoked;
}

} // namespace zima::app
