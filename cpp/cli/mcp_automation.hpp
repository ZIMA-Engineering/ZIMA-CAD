// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "settings.hpp"
#include <aitools.h>
#include <atomic>
#include <deque>

namespace zima::cli {
using McpJson=commands::Json;
McpJson query_topology(const workspace::Workspace&,const McpJson&);
McpJson measure_model(const workspace::Workspace&,const McpJson& options);
McpJson check_expectations(const McpJson& model,const McpJson& expect);

// One instance per client. No ambient file permissions, no persisted snapshots.
class McpAutomation {
public:
    using Reply=CadAi::CommandSession::Reply;
    McpAutomation(workspace::Workspace&,CadAi::CommandSession&,bool,const Settings&);
    McpJson summary(const McpJson&) const;
    static QJsonArray tools(bool modern);
    static bool handles(const QString&);
    Reply call(const QString&,const QJsonObject&);
    // Desktop computations report successful steps and may stop between them.
    std::function<bool(int)> progress;
    const std::atomic_bool* cancellation{};
    static void publish_edit(workspace::DocumentState&,const workspace::DocumentState&);
    void record_command(const QJsonObject&,const Reply&);
private:
    using Json=McpJson;
    workspace::Workspace& ws_;
    CadAi::CommandSession& session_;
    bool writable_;
    std::filesystem::path config_;
    Json catalogue(const Json&) const;
    Json components(const Json&);
    struct Checkpoint {
        workspace::DocumentState state;
        std::string occurrence,displayed;
        Json report;
    };
    std::map<std::string,Checkpoint> checkpoints_;
    std::deque<Json> recent_;
    Json state() const;
    Json run(const std::string&,const Json&);
    Json batch(const Json&,bool script=false);
    Json invoke(const std::string&,const Json&);
    Json checkpoint(const std::string&,const Json&);
    Json compare(const Json&,const Json&) const;
    Json parametric(const Json&);
    Json diagnose(const Json&);
    Json dependencies(const Json&);
    Json inspect(const Json&) const;
};
}
