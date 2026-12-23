// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <aitools.h>
#include <deque>
#include <memory>
#include <set>

namespace zima::workspace { class Workspace; }
namespace zima::cli {
// Owned by the desktop endpoint, independent of temporary client connections.
// Only the GUI thread handles the registry and publishes completed edits.
class McpAutomation;
class DesktopTools {
public:
    using Reply=CadAi::CommandSession::Reply;
    DesktopTools(workspace::Workspace*,QString,CadAi::CommandSession::Snapshot,
                 std::function<bool()>,std::function<void()>);
    void disconnect(){history_.reset();}
    Reply call(CadAi::CommandSession&,const QString&,const QJsonObject&,bool);
private:
    struct Job;
    std::shared_ptr<McpAutomation> history_;
    bool writable_{};
    QString directory_;
    workspace::Workspace* workspace_;
    QString config_;
    CadAi::CommandSession::Snapshot snapshot_;
    std::function<bool()> ready_;
    std::function<void()> changed_;
    std::deque<std::shared_ptr<Job>> jobs_;
    std::set<QString> used_;
    Reply finish(Job&,CadAi::CommandSession&);
};
}
